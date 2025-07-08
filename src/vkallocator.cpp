#include "vkallocator.h"

#include "debug_helper.h"

#if defined(MT_WITH_CUDA) || defined(MT_WITH_ROCM)
#define EXTERNAL_MEMORY
#endif

#if defined(MT_WITH_CUDA)
#include "cuda_runtime_api.h"
#elif defined(MT_WITH_ROCM)
#include <hip/hip_runtime_api.h>
#endif

#if defined(WIN32)
//# include <dxgi1_2.h>
#include <VersionHelpers.h>
#include <accctrl.h>
#include <aclapi.h>
#include <vulkan/vulkan_win32.h>
#endif

#if defined(WIN32)
struct WindowsSecurityDescriptor
{
	PSECURITY_DESCRIPTOR     pSD          = nullptr;
	PSID                     pEveryoneSID = nullptr;
	PACL                     pACL         = nullptr;
	SID_IDENTIFIER_AUTHORITY SIDAuthWorld = SECURITY_WORLD_SID_AUTHORITY;
	SECURITY_ATTRIBUTES      securityAttributes;

	WindowsSecurityDescriptor()
	{
		// create a well-known SID for the "Everyone" group
		if (!AllocateAndInitializeSid(&SIDAuthWorld,
		                              1,
		                              SECURITY_WORLD_RID,
		                              0,
		                              0,
		                              0,
		                              0,
		                              0,
		                              0,
		                              0,
		                              &pEveryoneSID)) {
			fprintf(stderr, "ERROR: Failed to create a \"world\"-sid!\n");
			throw std::runtime_error("Failed to create a \"world\"-sid!");
		}

		EXPLICIT_ACCESS explicitAccess;
		memset(&explicitAccess, 0, sizeof(EXPLICIT_ACCESS));
		explicitAccess.grfAccessPermissions =
		    STANDARD_RIGHTS_ALL | SPECIFIC_RIGHTS_ALL;
		explicitAccess.grfAccessMode       = SET_ACCESS;
		explicitAccess.grfInheritance      = INHERIT_ONLY;
		explicitAccess.Trustee.TrusteeForm = TRUSTEE_IS_SID;
		explicitAccess.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
		explicitAccess.Trustee.ptstrName   = (LPTSTR)pEveryoneSID;

		// create access control list with new explicit accesses
		if (SetEntriesInAcl(1, &explicitAccess, nullptr, &pACL) !=
		    ERROR_SUCCESS) {
			fprintf(stderr,
			        "ERROR: Failed to create access control list: %u\n",
			        GetLastError());
			throw std::runtime_error("Failed to create access control list!");
		}

		// Create and initialize security descriptor
		pSD = (PSECURITY_DESCRIPTOR)LocalAlloc(LPTR,
		                                       SECURITY_DESCRIPTOR_MIN_LENGTH);
		assert(pSD);
		if (!InitializeSecurityDescriptor(pSD, SECURITY_DESCRIPTOR_REVISION)) {
			fprintf(stderr,
			        "ERROR: Failed to initialize security descriptor: %u\n",
			        GetLastError());
			throw std::runtime_error(
			    "Failed to initialize security descriptor!");
		}

		if (!SetSecurityDescriptorDacl(pSD, true, pACL, false)) {
			fprintf(stderr,
			        "ERROR: Failed to add ACL to security descriptor: %u\n",
			        GetLastError());
			throw std::runtime_error(
			    "Failed to add ACL to security descriptor!");
		}

		securityAttributes.nLength              = sizeof(SECURITY_ATTRIBUTES);
		securityAttributes.lpSecurityDescriptor = pSD;
		securityAttributes.bInheritHandle       = true;
	}

	~WindowsSecurityDescriptor()
	{
		if (pEveryoneSID) FreeSid(pEveryoneSID);
		if (pACL) LocalFree(pACL);
		if (pSD) LocalFree(pSD);
	}
};
#endif

inline vk::ExternalMemoryHandleTypeFlagBits memory_handle_type()
{
#if defined(WIN32)
	return (IsWindows8OrGreater())
	           ? vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32
	           : vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32Kmt;
#else
	return vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd;
#endif
}

#if defined(MT_WITH_CUDA)
inline cudaExternalMemoryHandleType vk_to_cuda_memory_handle_type(
    vk::ExternalMemoryHandleTypeFlagBits vk)
{
	switch (vk) {
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32:
		return cudaExternalMemoryHandleTypeOpaqueWin32;
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32Kmt:
		return cudaExternalMemoryHandleTypeOpaqueWin32Kmt;
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd:
		return cudaExternalMemoryHandleTypeOpaqueFd;
	default:
		fprintf(stderr,
		        "Unknown/Invalid vulkan external memory handle type to convert "
		        "from!");
		assert(false);
		exit(EXIT_FAILURE);
	}
}
#elif defined(MT_WITH_ROCM)
inline hipExternalMemoryHandleType vk_to_hip_memory_handle_type(
    vk::ExternalMemoryHandleTypeFlagBits vk)
{
	switch (vk) {
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32:
		return hipExternalMemoryHandleTypeOpaqueWin32;
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32Kmt:
		return hipExternalMemoryHandleTypeOpaqueWin32Kmt;
	case vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd:
		return hipExternalMemoryHandleTypeOpaqueFd;
	default:
		fprintf(stderr,
		        "Unknown/Invalid vulkan external memory handle type to convert "
		        "from!");
		assert(false);
		exit(EXIT_FAILURE);
	}
}
#endif

inline void *get_mem_handle(vk::Device                           device,
                            vk::DeviceMemory                     memory,
                            vk::ExternalMemoryHandleTypeFlagBits handleType)
{
#if defined(WIN32)
	VkMemoryGetWin32HandleInfoKHR vkMemoryGetWin32HandleInfoKHR{};
	vkMemoryGetWin32HandleInfoKHR.sType =
	    VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
	vkMemoryGetWin32HandleInfoKHR.pNext  = nullptr;
	vkMemoryGetWin32HandleInfoKHR.memory = memory;
	vkMemoryGetWin32HandleInfoKHR.handleType =
	    (VkExternalMemoryHandleTypeFlagBits)handleType;

	HANDLE                        handle{0};
	PFN_vkGetMemoryWin32HandleKHR fpGetMemoryWin32HandleKHR =
	    (PFN_vkGetMemoryWin32HandleKHR)device.getProcAddr(
	        "vkGetMemoryWin32HandleKHR");
	assert(fpGetMemoryWin32HandleKHR);
	if (fpGetMemoryWin32HandleKHR(
	        device, &vkMemoryGetWin32HandleInfoKHR, &handle) != VK_SUCCESS) {
		fprintf(stderr,
		        "ERROR: Failed to retrieve win32 handle from vulkan memory!");
		throw std::runtime_error(
		    "Failed to retrieve win32 handle from vulkan memory!");
	}
	return (void *)handle;

#else

	int                  fd = -1;
	VkMemoryGetFdInfoKHR vkMemoryGetFdInfoKHR{};
	vkMemoryGetFdInfoKHR.sType  = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
	vkMemoryGetFdInfoKHR.pNext  = nullptr;
	vkMemoryGetFdInfoKHR.memory = memory;
	vkMemoryGetFdInfoKHR.handleType =
	    (VkExternalMemoryHandleTypeFlagBits)handleType;

	PFN_vkGetMemoryFdKHR fpGetMemoryFdKHR =
	    (PFN_vkGetMemoryFdKHR)device.getProcAddr("vkGetMemoryFdKHR");
	assert(fpGetMemoryFdKHR);
	if (fpGetMemoryFdKHR(device, &vkMemoryGetFdInfoKHR, &fd) != VK_SUCCESS) {
		fprintf(
		    stderr,
		    "ERROR: Failed to retrieve file descriptor from vulkan memory!");
		assert(false);
		exit(EXIT_FAILURE);
	}
	return (void *)(uintptr_t)fd;

#endif
}

inline uint32_t find_memory_type(
    vk::PhysicalDevice const     &physicalDevice,
    vk::MemoryRequirements const &memoryRequirements,
    vk::MemoryPropertyFlags       memoryProperties)
{
	vk::PhysicalDeviceMemoryProperties supportedMemProperties =
	    physicalDevice.getMemoryProperties();
	uint32_t memoryTypeIdx{~0u};
	for (uint32_t i = 0; i < supportedMemProperties.memoryTypeCount; i++) {
		if (memoryRequirements.memoryTypeBits & (1 << i) &&
		    (supportedMemProperties.memoryTypes[i].propertyFlags &
		     memoryProperties) == memoryProperties) {
			memoryTypeIdx = i;
			break;
		}
	}
	assert(memoryTypeIdx != ~0u);
	return memoryTypeIdx;
}

inline void check_image_properties(
    CudaAccessibleAllocator           *pAllocator,
    VkImageCreateInfo const           &imgCInfo,
    VkExternalMemoryHandleTypeFlagBits extMemHandleType)
{
	VkPhysicalDeviceExternalImageFormatInfo externalFormatInfo{};
	externalFormatInfo.sType =
	    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
	externalFormatInfo.pNext      = nullptr;
	externalFormatInfo.handleType = extMemHandleType;

	VkPhysicalDeviceImageFormatInfo2 formatInfo{};
	formatInfo.sType  = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
	formatInfo.pNext  = &externalFormatInfo;
	formatInfo.format = imgCInfo.format;
	formatInfo.type   = imgCInfo.imageType;
	formatInfo.tiling = imgCInfo.tiling;
	formatInfo.usage  = imgCInfo.usage;
	formatInfo.flags  = imgCInfo.flags;

	// still unsure if i do this like it is supposed to be done
	VkExternalImageFormatProperties externalProperties{};
	externalProperties.sType =
	    VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
	externalProperties.pNext = nullptr;
	VkImageFormatProperties2 properties;
	properties.pNext = &externalProperties;
	VkResult res     = vkGetPhysicalDeviceImageFormatProperties2(
        pAllocator->physicalDevice, &formatInfo, &properties);

	if (res == VK_ERROR_FORMAT_NOT_SUPPORTED ||
	    (externalProperties.externalMemoryProperties.compatibleHandleTypes &
	     extMemHandleType) != extMemHandleType) {
		fprintf(stderr,
		        "ERROR: Unsupported image create info for the needed external "
		        "memory handle type!");
		assert(false);
		exit(EXIT_FAILURE);
	} else if (res != VK_SUCCESS) {
		assert(false);
		exit(EXIT_FAILURE);
	}
}

inline void check_buffer_properties(
    CudaAccessibleAllocator           *pAllocator,
    VkBufferCreateInfo const          &bufCInfo,
    VkExternalMemoryHandleTypeFlagBits extMemHandleType)
{
	VkPhysicalDeviceExternalBufferInfo externalBufferInfo;
	externalBufferInfo.sType =
	    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO;
	externalBufferInfo.pNext                            = 0;
	externalBufferInfo.flags                            = bufCInfo.flags;
	externalBufferInfo.usage                            = bufCInfo.usage;
	externalBufferInfo.handleType                       = extMemHandleType;
	VkExternalBufferProperties externalBufferProperties = {};
	externalBufferProperties.sType =
	    VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES;
	vkGetPhysicalDeviceExternalBufferProperties(pAllocator->physicalDevice,
	                                            &externalBufferInfo,
	                                            &externalBufferProperties);
	if ((externalBufferProperties.externalMemoryProperties
	         .compatibleHandleTypes &
	     extMemHandleType) != extMemHandleType) {
		fprintf(stderr,
		        "ERROR: Unsupported buffer create info for the needed external "
		        "memory handle type!");
		assert(false);
		exit(EXIT_FAILURE);
	}
}

void CudaAccessibleAllocator::allocate(
    vk::MemoryRequirements const &memoryRequirements,
    vk::MemoryPropertyFlags       memoryProperties,
    VkFlags                       extMemHandleType_,
    vk::DeviceMemory             &vkDeviceMemOut,
    void                        **pCudaMemOut)
{
#ifdef EXTERNAL_MEMORY
	vk::ExternalMemoryHandleTypeFlagBits extMemHandleType{extMemHandleType_};
	// 1. allocate externally visible memory with
	// platform dependent external memory infos
	{
		uint32_t memoryTypeIdx = find_memory_type(
		    physicalDevice, memoryRequirements, memoryProperties);

#ifdef WIN32
		WindowsSecurityDescriptor        winSecurityDescriptor;
		VkExportMemoryWin32HandleInfoKHR exportMemoryWin32HandleInfoKHR;
		exportMemoryWin32HandleInfoKHR.sType =
		    VK_STRUCTURE_TYPE_EXPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
		exportMemoryWin32HandleInfoKHR.pNext = nullptr;
		exportMemoryWin32HandleInfoKHR.pAttributes =
		    &winSecurityDescriptor.securityAttributes;
		exportMemoryWin32HandleInfoKHR.dwAccess =
		    0x80000000L |
		    1;  // DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE
		exportMemoryWin32HandleInfoKHR.name = (LPCWSTR) nullptr;
#endif

		vk::ExportMemoryAllocateInfoKHR exportMemoryAllocateInfoKHR{};
		exportMemoryAllocateInfoKHR.handleTypes = extMemHandleType;
#ifdef WIN32
		exportMemoryAllocateInfoKHR.pNext =
		    extMemHandleType &
		            vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32
		        ? &exportMemoryWin32HandleInfoKHR
		        : nullptr;
#endif

		vk::MemoryAllocateInfo allocInfo;
		allocInfo.setAllocationSize(memoryRequirements.size)
		    .setMemoryTypeIndex(memoryTypeIdx)
		    .setPNext(&exportMemoryAllocateInfoKHR);
		vkDeviceMemOut = device.allocateMemory(allocInfo, nullptr, dldi).value;
	}

#ifdef MT_WITH_CUDA
	// 2. acquire cuda external memory handle (importing it)
    cudaExternalMemoryHandleDesc externalMemoryHandleDesc{};
    externalMemoryHandleDesc.type =
        vk_to_cuda_memory_handle_type(extMemHandleType);
#elif defined(MT_WITH_ROCM)
    // 2. acquire hip external memory handle (importing it)
    hipExternalMemoryHandleDesc externalMemoryHandleDesc{};
    externalMemoryHandleDesc.type =
        vk_to_hip_memory_handle_type(extMemHandleType);
#endif

    externalMemoryHandleDesc.size = memoryRequirements.size;
#ifdef WIN32
    externalMemoryHandleDesc.handle.win32.handle =
        (HANDLE)get_mem_handle(device, vkDeviceMemOut, extMemHandleType);
#else
    externalMemoryHandleDesc.handle.fd = (int)(uintptr_t)get_mem_handle(
            device, vkDeviceMemOut, extMemHandleType);
#endif

#ifdef MT_WITH_CUDA
    auto successful = cudaImportExternalMemory((cudaExternalMemory_t *)pCudaMemOut,
                &externalMemoryHandleDesc) == cudaSuccess;
#elif defined(MT_WITH_ROCM)
    auto successful = hipImportExternalMemory((hipExternalMemory_t *)pCudaMemOut,
                &externalMemoryHandleDesc) == hipSuccess;
#endif
    if (!successful) {
        fprintf(
                stderr,
                "ERROR: failed to import vulkan as external memory!\n");
        assert(false);
        exit(EXIT_FAILURE);
    }
#else
    cuda_missing();
#endif
}

void CudaAccessibleBufferAllocation::allocate(vk::BufferCreateInfo &info,
                                              VkFlags     memoryProperties,
                                              vk::Buffer *pBufferOut)
{
#if defined(MT_WITH_CUDA)
	vk::ExternalMemoryHandleTypeFlagBits handleType = memory_handle_type();

#if defined(DEBUG)
	check_buffer_properties(pAllocator,
	                        (VkBufferCreateInfo)info,
	                        (VkExternalMemoryHandleTypeFlagBits)handleType);
#endif

	vk::ExternalMemoryBufferCreateInfo externalMemBufferCInfo{};
	externalMemBufferCInfo.setHandleTypes(handleType);
	info.setPNext(&externalMemBufferCInfo);
	*pBufferOut =
	    pAllocator->device.createBuffer(info, nullptr, pAllocator->dldi).value;

	vk::MemoryRequirements memoryRequirements =
	    pAllocator->device.getBufferMemoryRequirements(*pBufferOut,
	                                                   pAllocator->dldi);
	size = memoryRequirements.size;

	// 2. allocate externally visible memory
	pAllocator->allocate(memoryRequirements,
	                     vk::MemoryPropertyFlags(memoryProperties),
	                     (VkFlags)handleType,
	                     vkDeviceMemory,
	                     &cudaMemory);

	// 3. bind the buffer to the externally visible memory
	CHECK_VK_ERROR(pAllocator->device.bindBufferMemory(
	    *pBufferOut, vkDeviceMemory, 0, pAllocator->dldi));

	// 4. get mapped cuda accessible buffer pointer
	// apparently this buffer stays valid for the lifetime
	// of the buffer
	cudaExternalMemoryBufferDesc externalMemBufferDesc{};
	externalMemBufferDesc.offset = 0;
	externalMemBufferDesc.size   = size;
	externalMemBufferDesc.flags  = 0;
	cudaError_t err =
	    cudaExternalMemoryGetMappedBuffer(&cudaAccessibleData,
	                                      (cudaExternalMemory_t)cudaMemory,
	                                      &externalMemBufferDesc);
	assert(err == cudaSuccess);

#elif defined(MT_WITH_ROCM)
	vk::ExternalMemoryHandleTypeFlagBits handleType = memory_handle_type();

#if defined(DEBUG)
	check_buffer_properties(pAllocator,
	                        (VkBufferCreateInfo)info,
	                        (VkExternalMemoryHandleTypeFlagBits)handleType);
#endif

	vk::ExternalMemoryBufferCreateInfo externalMemBufferCInfo{};
	externalMemBufferCInfo.setHandleTypes(handleType);
	info.setPNext(&externalMemBufferCInfo);
	*pBufferOut =
	    pAllocator->device.createBuffer(info, nullptr, pAllocator->dldi).value;

	vk::MemoryRequirements memoryRequirements =
	    pAllocator->device.getBufferMemoryRequirements(*pBufferOut,
	                                                   pAllocator->dldi);
	size = memoryRequirements.size;

	// 2. allocate externally visible memory
	pAllocator->allocate(memoryRequirements,
	                     vk::MemoryPropertyFlags(memoryProperties),
	                     (VkFlags)handleType,
	                     vkDeviceMemory,
	                     &cudaMemory);

	// 3. bind the buffer to the externally visible memory
	CHECK_VK_ERROR(pAllocator->device.bindBufferMemory(
	    *pBufferOut, vkDeviceMemory, 0, pAllocator->dldi));

	// 4. get mapped hip accessible buffer pointer
	// apparently this buffer stays valid for the lifetime
	// of the buffer
	hipExternalMemoryBufferDesc externalMemBufferDesc{};
	externalMemBufferDesc.offset = 0;
	externalMemBufferDesc.size   = size;
	externalMemBufferDesc.flags  = 0;
	hipError_t err =
	    hipExternalMemoryGetMappedBuffer(&cudaAccessibleData,
	                                     (hipExternalMemory_t)cudaMemory,
	                                     &externalMemBufferDesc);
	assert(err == hipSuccess);
#else
	cuda_missing();
#endif
}

void CudaAccessibleBufferAllocation::destroy(vk::Buffer buffer)
{
#if defined(MT_WITH_CUDA)
	// we only do buffer representation around here
	// rest is allocators responsibility
	pAllocator->device.destroyBuffer(buffer, nullptr, pAllocator->dldi);
	pAllocator->free(this);
#elif defined(MT_WITH_ROCM)
	// we only do buffer representation around here
	// rest is allocators responsibility
	pAllocator->device.destroyBuffer(buffer, nullptr, pAllocator->dldi);
	pAllocator->free(this);
#else
	cuda_missing();
#endif
}

void CudaAccessibleBufferAllocation::map(void **data)
{
#if defined(MT_WITH_CUDA)
	vkMapMemory(pAllocator->device, vkDeviceMemory, 0, size, 0, data);
#elif defined(MT_WITH_ROCM)
	vkMapMemory(pAllocator->device, vkDeviceMemory, 0, size, 0, data);
#else
	cuda_missing();
#endif
}

void CudaAccessibleBufferAllocation::unmap()
{
#if defined(MT_WITH_CUDA)
	vkUnmapMemory(pAllocator->device, vkDeviceMemory);
#elif defined(MT_WITH_ROCM)
	vkUnmapMemory(pAllocator->device, vkDeviceMemory);
#endif
}

void CudaAccessibleImageAllocation::allocate(VkImageCreateInfo &info,
                                             VkFlags    memoryProperties,
                                             vk::Image *pImageOut)
{
#if defined(MT_WITH_CUDA)
	// 1. create image
	vk::ExternalMemoryHandleTypeFlagBits handleType = memory_handle_type();

#if defined(DEBUG)
	// check_image_properties(pAllocator,
	//                        (VkImageCreateInfo)info,
	//                        (VkExternalMemoryHandleTypeFlagBits)handleType);
#endif

	info.tiling = VK_IMAGE_TILING_LINEAR;
	vk::ExternalMemoryImageCreateInfo externalMemImageInfo;
	externalMemImageInfo.setHandleTypes(handleType);
	info.pNext = &externalMemImageInfo;
	*pImageOut =
	    pAllocator->device.createImage(info, nullptr, pAllocator->dldi).value;
	vk::MemoryRequirements memReqs =
	    pAllocator->device.getImageMemoryRequirements(*pImageOut,
	                                                  pAllocator->dldi);

	size = memReqs.size;

	pAllocator->allocate(memReqs,
	                     vk::MemoryPropertyFlags(memoryProperties),
	                     (VkFlags)handleType,
	                     vkDeviceMemory,
	                     &cudaMemory);

	pAllocator->device.bindImageMemory(
	    *pImageOut, vkDeviceMemory, 0, pAllocator->dldi);

	cudaExternalMemoryBufferDesc externalMemBufferDesc{};
	externalMemBufferDesc.offset = 0;
	externalMemBufferDesc.size   = size;
	externalMemBufferDesc.flags  = 0;
	cudaError_t err =
	    cudaExternalMemoryGetMappedBuffer(&cudaAccessibleData,
	                                      (cudaExternalMemory_t)cudaMemory,
	                                      &externalMemBufferDesc);
	assert(err == cudaSuccess);

#elif defined(MT_WITH_ROCM)
	// 1. create image
	vk::ExternalMemoryHandleTypeFlagBits handleType = memory_handle_type();

#if defined(DEBUG)
	// check_image_properties(pAllocator,
	//                        (VkImageCreateInfo)info,
	//                        (VkExternalMemoryHandleTypeFlagBits)handleType);
#endif

	info.tiling = VK_IMAGE_TILING_LINEAR;
	vk::ExternalMemoryImageCreateInfo externalMemImageInfo;
	externalMemImageInfo.setHandleTypes(handleType);
	info.pNext = &externalMemImageInfo;
	*pImageOut =
	    pAllocator->device.createImage(info, nullptr, pAllocator->dldi).value;
	vk::MemoryRequirements memReqs =
	    pAllocator->device.getImageMemoryRequirements(*pImageOut,
	                                                  pAllocator->dldi);

	size = memReqs.size;

	pAllocator->allocate(memReqs,
	                     vk::MemoryPropertyFlags(memoryProperties),
	                     (VkFlags)handleType,
	                     vkDeviceMemory,
	                     &cudaMemory);

	pAllocator->device.bindImageMemory(
	    *pImageOut, vkDeviceMemory, 0, pAllocator->dldi);

	hipExternalMemoryBufferDesc externalMemBufferDesc{};
	externalMemBufferDesc.offset = 0;
	externalMemBufferDesc.size   = size;
	externalMemBufferDesc.flags  = 0;
	hipError_t err =
	    hipExternalMemoryGetMappedBuffer(&cudaAccessibleData,
	                                     (hipExternalMemory_t)cudaMemory,
	                                     &externalMemBufferDesc);
	assert(err == hipSuccess);
#else
	cuda_missing();
#endif
}

void CudaAccessibleImageAllocation::destroy(vk::Image img)
{
#if defined(MT_WITH_CUDA)
	pAllocator->device.destroyImage(img, nullptr, pAllocator->dldi);
	pAllocator->free(this);
#elif defined(MT_WITH_ROCM)
	pAllocator->device.destroyImage(img, nullptr, pAllocator->dldi);
	pAllocator->free(this);
#else
	cuda_missing();
#endif
}

VkAllocatorAllocation SimpleVulkanAllocator::allocate(
    vk::MemoryRequirements memoryRequirements, VkFlags memoryProperties)
{
	auto memProperties = physicalDevice.getMemoryProperties();

	uint32_t memoryTypeIdx{~0u};
	for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
		if (memoryRequirements.memoryTypeBits & (1 << i) &&
		    (((VkFlags)memProperties.memoryTypes[i].propertyFlags) &
		     memoryProperties) == memoryProperties) {
			memoryTypeIdx = i;
			break;
		}
	}

	assert(memoryTypeIdx != ~0u);

	vk::MemoryAllocateInfo allocInfo;
	allocInfo.setAllocationSize(memoryRequirements.size)
	    .setMemoryTypeIndex(memoryTypeIdx);

	VkAllocatorAllocation allocation;
	vkAllocateMemory((VkDevice)device,
	                 (VkMemoryAllocateInfo *)&allocInfo,
	                 nullptr,
	                 (VkDeviceMemory *)&allocation.memory);
	allocation.size = memoryRequirements.size;
	return allocation;
}

void SimpleVulkanAllocator::createBuffer(vk::BufferCreateInfo &info,
                                         vk::Buffer           *buffer,
                                         size_t                size,
                                         VkFlags               memoryProperties)
{
	vkCreateBuffer((VkDevice)device,
	               (VkBufferCreateInfo *)&info,
	               nullptr,
	               (VkBuffer *)buffer);
	vk::MemoryRequirements memoryRequirements =
	    device.getBufferMemoryRequirements(*buffer);
	VkAllocatorAllocation allocation =
	    allocate(memoryRequirements, memoryProperties);

	CHECK_VK_ERROR(device.bindBufferMemory(*buffer, allocation.memory, 0));
}

void SimpleVulkanAllocator::free(VkAllocatorAllocation allocation)
{
	vkFreeMemory((VkDevice)device, (VkDeviceMemory)allocation.memory, nullptr);
	// device.freeMemory(allocation.memory);
}

void VmaBufferAllocation::allocate(vk::BufferCreateInfo &info,
                                   VkFlags               memoryProperties,
                                   vk::Buffer           *pBufferOut)
{
	allocCreateInfo.requiredFlags = memoryProperties;
	VmaAllocationInfo allocInfo   = {};
	// vmaCreateBuffer(allocator,
	//                 reinterpret_cast<VkBufferCreateInfo *>(&info),
	//                 &allocCreateInfo,
	//                 reinterpret_cast<VkBuffer *>(pBufferOut),
	//                 &allocation,
	//                 &allocInfo);

	VkResult res = vmaCreateBufferWithAlignment(allocator,
	                             reinterpret_cast<VkBufferCreateInfo *>(&info),
	                             &allocCreateInfo,
	                             64,
	                             reinterpret_cast<VkBuffer *>(pBufferOut),
	                             &allocation,
	                             &allocInfo);
	if (res != VK_SUCCESS) {
		fprintf(stderr, "ERROR: could not allocate buffer\n");
		assert(false);
		exit(EXIT_FAILURE);
	}
}

void VmaBufferAllocation::destroy(vk::Buffer buffer)
{
	vmaDestroyBuffer(allocator, buffer, allocation);
}

void VmaBufferAllocation::map(void **data)
{
	vmaMapMemory(allocator, allocation, data);
}

void VmaBufferAllocation::unmap() { vmaUnmapMemory(allocator, allocation); }

void VmaBufferAllocation::resize(vk::Buffer &buffer, size_t newsize)
{
	vmaFreeMemory(allocator, allocation);
	VmaAllocationInfo allocInfo = {};
	vmaAllocateMemoryForBuffer(
	    allocator, buffer, &allocCreateInfo, &allocation, &allocInfo);
	vmaBindBufferMemory(allocator, allocation, buffer);
}

void VmaImageAllocation::allocate(VkImageCreateInfo &info,
                                  VkFlags            memoryFlags,
                                  vk::Image         *pImageOut)
{
	allocCreateInfo.requiredFlags = GPUVisible::flags | memoryFlags;
	VmaAllocationInfo allocInfo   = {};
	auto              res         = vmaCreateImage(allocator,
                              reinterpret_cast<VkImageCreateInfo *>(&info),
                              &allocCreateInfo,
                              reinterpret_cast<VkImage *>(pImageOut),
                              &allocation,
                              &allocInfo);

	if (res != VK_SUCCESS) dbout(vk::to_string(vk::Result(res)).c_str());
}

void VmaImageAllocation::destroy(vk::Image img)
{
	vmaDestroyImage(allocator, img, allocation);
}

