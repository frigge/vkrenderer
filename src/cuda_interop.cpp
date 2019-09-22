template<typename T>
struct CudaVkMemoryMapper
{
	int getVkMemHandle(
	    VkExternalMemoryHandleTypeFlagsKHR externalMemoryHandleType)
	{
		if (externalMemoryHandleType ==
		    VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT) {
			int fd;

			VkMemoryGetFdInfoKHR vkMemoryGetFdInfoKHR = {};
			vkMemoryGetFdInfoKHR.sType =
			    VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
			vkMemoryGetFdInfoKHR.pNext  = NULL;
			vkMemoryGetFdInfoKHR.memory = vertexBufferMemory;
			vkMemoryGetFdInfoKHR.handleType =
			    VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR;

			fpGetMemoryFdKHR(device, &vkMemoryGetFdInfoKHR, &fd);

			return fd;
		}
		return -1;
	}

	CudaVkMemoryMapper(VertexBuffer buffer, size_t elementCnt)
	{
		cudaExternalMemoryHandleDesc cudaExtMemHandleDesc;
		memset(&cudaExtMemHandleDesc, 0, sizeof(cudaExtMemHandleDesc));
		cudaExtMemHandleDesc.type = cudaExternalMemoryHandleTypeOpaqueFd;
		cudaExtMemHandleDesc.handle.fd =
		    getVkMemHandle(VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT);
		auto size = elementCnt * sizeof(T);
		cudaExtMemHandleDesc.size = size;

		checkCudaErrors(cudaImportExternalMemory(&buffer.buffer,
		                                         &cudaExtMemHandleDesc));

		cudaExternalMemoryBufferDesc cudaExtBufferDesc;
		cudaExtBufferDesc.offset = 0;
		cudaExtBufferDesc.size   = size;
		cudaExtBufferDesc.flags  = 0;

		checkCudaErrors(cudaExternalMemoryGetMappedBuffer(
		    &ptr_, buffer.buffer, &cudaExtBufferDesc));
	}

	T *ptr_;
};
