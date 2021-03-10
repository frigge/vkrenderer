#include "vkallocator.h"

#if defined(WIN32)
#include <VersionHelpers.h>
#include <accctrl.h>
#include <aclapi.h>
#endif

#if defined(WIN32)
struct WindowsSecurityDescriptor
{
	PSECURITY_DESCRIPTOR     pSD          = nullptr;
	PSID                     pEveryoneSID = nullptr;
	PACL                     pACL         = nullptr;
	SID_IDENTIFIER_AUTHORITY SIDAuthWorld = SECURITY_WORLD_SID_AUTHORITY;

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

		if (!SetSecurityDescriptorDacl(&pSD, true, pACL, false)) {
			fprintf(stderr,
			        "ERROR: Failed to add ACL to security descriptor: %u\n",
			        GetLastError());
			throw std::runtime_error(
			    "Failed to add ACL to security descriptor!");
		}
	}

	~WindowsSecurityDescriptor()
	{
		if (pEveryoneSID) FreeSid(pEveryoneSID);
		if (pACL) LocalFree(pACL);
		if (pSD) LocalFree(pSD);
	}
};
#endif

VkExternalMemoryHandleTypeFlagBits memory_handle_type()
{
#if defined(WIN32)
	return (IsWindows8OrGreater())
	           ? VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT
	           : VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_KMT_BIT;
#else
	return VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif
}

cudaExternalMemoryHandleType vk_to_cuda_memory_handle_type(
    VkExternalMemoryHandleTypeFlagBits vk)
{
	switch (vk) {
	case VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT:
		return cudaExternalMemoryHandleTypeOpaqueWin32;
	case VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_KMT_BIT:
		return cudaExternalMemoryHandleTypeOpaqueWin32Kmt;
	case VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT:
		return cudaExternalMemoryHandleTypeOpaqueFd;
	default:
		throw std::runtime_error(
		    "Unknown vulkan external memory handle type to convert from!");
	}
}


void *get_mem_handle(vk::Device                         device,
                     vk::DeviceMemory                   memory,
                     VkExternalMemoryHandleTypeFlagBits handleType)
{
#if defined(WIN32)
	VkMemoryGetWin32HandleInfoKHR vkMemoryGetWin32HandleInfoKHR{};
	vkMemoryGetWin32HandleInfoKHR.sType =
	    VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
	vkMemoryGetWin32HandleInfoKHR.pNext      = nullptr;
	vkMemoryGetWin32HandleInfoKHR.memory     = memory;
	vkMemoryGetWin32HandleInfoKHR.handleType = handleType;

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
	vkMemoryGetFdInfoKHR.sType      = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
	vkMemoryGetFdInfoKHR.pNext      = nullptr;
	vkMemoryGetFdInfoKHR.memory     = memory;
	vkMemoryGetFdInfoKHR.handleType = handleType;

	PFN_vkGetMemoryFdKHR fpGetMemoryFdKHR =
	    (PFN_vkGetMemoryFdKHR)device.getProcAddr("vkGetMemoryFdKHR");
	assert(fpGetMemoryFdKHR);
	if (fpGetMemoryFdKHR(device, &vkMemoryGetFdInfoKHR, &fd) != VK_SUCCESS) {
		fprintf(
		    stderr,
		    "ERROR: Failed to retrieve file descriptor from vulkan memory!");
		throw std::runtime_error(
		    "Failed to retrieve file descriptor from vulkan memory!");
	}
	return (void *)(uintptr_t)fd;

#endif
}

VkAllocatorAllocation SimpleVulkanAllocator::allocate(
    vk::MemoryRequirements memoryRequirements,
    VkFlags                memoryProperties,
    void *                 pNext)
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
	    .setMemoryTypeIndex(memoryTypeIdx)
	    .setPNext(pNext);

	VkAllocatorAllocation allocation;
	allocation.memory = device.allocateMemory(allocInfo);
	allocation.size   = memoryRequirements.size;
	return allocation;
}

void SimpleVulkanAllocator::createBuffer(vk::BufferCreateInfo &info,
                                         vk::Buffer *          buffer,
                                         VkFlags               memoryProperties)
{
	*buffer = device.createBuffer(info);
	vk::MemoryRequirements memoryRequirements =
	    device.getBufferMemoryRequirements(*buffer);

	VkAllocatorAllocation allocation =
	    allocate(memoryRequirements, memoryProperties);
	device.bindBufferMemory(*buffer, allocation.memory, 0);
}

void SimpleVulkanAllocator::free(VkAllocatorAllocation allocation)
{
	vkFreeMemory((VkDevice)device, (VkDeviceMemory)allocation.memory, nullptr);
	// device.freeMemory(allocation.memory);
}


VkAllocatorAllocation CudaAccessibleAllocation::allocate(
    vk::MemoryRequirements const &     memoryRequirements,
    VkMemoryPropertyFlags              memoryProperties,
    VkExternalMemoryHandleTypeFlagsKHR extMemHandleType)
{
	VkExportMemoryAllocateInfoKHR vulkanExportMemoryAllocateInfoKHR{};
	vulkanExportMemoryAllocateInfoKHR.sType =
	    VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO_KHR;
#if defined(WIN32)
	// TODO: the lifetime of the security descriptor
	// may need to exceed this scope
	WindowsSecurityDescriptor descriptor;
	SECURITY_ATTRIBUTES       winSecurityAttributes;
	winSecurityAttributes.nLength              = sizeof(SECURITY_ATTRIBUTES);
	winSecurityAttributes.lpSecurityDescriptor = descriptor.pSD;
	winSecurityAttributes.bInheritHandle       = true;

	VkExportMemoryWin32HandleInfoKHR vulkanExportMemoryWin32HandleInfoKHR{};
	vulkanExportMemoryWin32HandleInfoKHR.sType =
	    VK_STRUCTURE_TYPE_EXPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
	vulkanExportMemoryWin32HandleInfoKHR.pNext       = nullptr;
	vulkanExportMemoryWin32HandleInfoKHR.pAttributes = &winSecurityAttributes;
	// TODO weird unspecified dword; in sample
	// DXGI_SHARED_RESOURCE_WRITE and _READ were used,
	// which are equivalent to the used values here
	vulkanExportMemoryWin32HandleInfoKHR.dwAccess = 0x80000000L | 1;
	vulkanExportMemoryWin32HandleInfoKHR.name     = (LPCWSTR) nullptr;
	vulkanExportMemoryAllocateInfoKHR.pNext =
	    (extMemHandleType & VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR)
	        ? &vulkanExportMemoryWin32HandleInfoKHR
	        : nullptr;
	;
	vulkanExportMemoryAllocateInfoKHR.handleTypes = extMemHandleType;
#else
	vulkanExportMemoryAllocateInfoKHR.pNext = nullptr;
	vulkanExportMemoryAllocateInfoKHR.handleTypes =
	    VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

	return pAllocator->allocate(memoryRequirements,
	                            memoryProperties,
	                            &vulkanExportMemoryAllocateInfoKHR);
}

void CudaAccessibleAllocation::createBuffer(
    vk::BufferCreateInfo &info,
    vk::Buffer &          buffer,
    VkMemoryPropertyFlags memoryProperties)
{
	// create vulkan buffer
	buffer = pAllocator->device.createBuffer(info);
	vk::MemoryRequirements memRequirements =
	    pAllocator->device.getBufferMemoryRequirements(buffer);

	// allocate vulkan memory for buffer
	VkExternalMemoryHandleTypeFlagBits handleType = memory_handle_type();
	vulkanAllocation =
	    this->allocate(memRequirements, memoryProperties, handleType);
	pAllocator->device.bindBufferMemory(buffer, vulkanAllocation.memory, 0);

	// cuda "allocation" / more of a "get the reference"
	cudaExternalMemoryHandleDesc externalMemoryHandleDesc{};
	externalMemoryHandleDesc.type = vk_to_cuda_memory_handle_type(handleType);
	externalMemoryHandleDesc.size = vulkanAllocation.size;

#if defined(WIN32)
	externalMemoryHandleDesc.handle.win32.handle = (HANDLE)get_mem_handle(
	    pAllocator->device, vulkanAllocation.memory, handleType);
#else
	externalMemoryHandleDesc.handle.fd = (int)(uintptr_t)get_mem_handle(
	    pAllocator->device, vulkanAllocation.memory, handleType);
#endif

	if (cudaImportExternalMemory(&cudaMemory, &externalMemoryHandleDesc) !=
	    cudaSuccess) {
		fprintf(stderr, "ERROR: Failed to import external memory to cuda!\n");
		throw std::runtime_error("Failed to import external memory to cuda!");
	}

	//TODO mapping permanent?
	cudaExternalMemoryBufferDesc externalMemBufferDesc{};
	externalMemBufferDesc.offset = 0;
	externalMemBufferDesc.size   = vulkanAllocation.size;
	externalMemBufferDesc.flags  = 0;
	if (cudaExternalMemoryGetMappedBuffer(
		&cudaAccessibleBuffer, cudaMemory, &externalMemBufferDesc) !=
		cudaSuccess) {
		fprintf(stderr, "ERROR: Failed to map cuda accessible buffer!\n");
		throw std::runtime_error("Failed to map cuda accessible buffer!");
	}
}


void CudaAccessibleAllocation::destroy(vk::Buffer buffer)
{
	vkDestroyBuffer((VkDevice)pAllocator->device, (VkBuffer)buffer, nullptr);
	/* allocator->device.destroyBuffer(buffer); */
	pAllocator->free(vulkanAllocation);
	cudaDestroyExternalMemory(cudaMemory);
}

void CudaAccessibleAllocation::map(void *data)
{
	pAllocator->device.mapMemory(
	    vulkanAllocation.memory, 0, vulkanAllocation.size);
}

void CudaAccessibleAllocation::unmap()
{
	pAllocator->device.unmapMemory(vulkanAllocation.memory);
}