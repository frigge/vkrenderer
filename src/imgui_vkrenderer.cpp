#include "renderer.h"
#include "rendergraph.h"
#include "texture.h"
#include "imgui_vkrenderer.h"

void initImGui(GLFWwindow *        window,
               RenderGraph::Graph &graph,
               Renderer &          renderer,
               bool                docking)
{
	// Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;       // Enable Keyboard Controls
	if (docking)
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;           // Enable Docking

    ImGui::StyleColorsDark();

	ImGuiStyle &style = ImGui::GetStyle();
	style.WindowRounding = 0.0f;
	style.Colors[ImGuiCol_WindowBg].w = 1.0f;

	// Setup Platform/Renderer bindings
	// Setup back-end capabilities flags
	io.BackendRendererName = "imgui_impl_vulkan";
	io.BackendFlags |=
	    ImGuiBackendFlags_RendererHasVtxOffset;  // We can honor the // ImDrawCmd::VtxOffset field,
	                                             // allowing for large meshes.
	io.BackendFlags |=
	    ImGuiBackendFlags_RendererHasViewports;  // We can create
	                                             // multi-viewports on the
	                                             // Renderer side (optional)

	// Upload Fonts
	unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

	Texture tx(width, height, VK_FORMAT_R8G8B8A8_UNORM);
	std::memcpy(tx.data(), pixels, tx.size());
	auto &   imguiAssetNode = graph.getAssetNode("imgui/asset");
	auto &   fontImageNode  = graph.getImageNode("imgui/fonts");
	auto &fontDescriptorSetNode = graph.getDescriptorSetNode("imgui/imgui");
	fontDescriptorSetNode.init(&graph, &renderer);
	intptr_t fontDescriptorSetIdx = fontDescriptorSetNode.idx;

	fontImageNode.width  = width;
	fontImageNode.height = height;

	fontImageNode.usage |=
	    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	fontImageNode.createImage(&graph, &renderer);

	io.Fonts->TexID = (ImTextureID)fontDescriptorSetIdx;
	RenderGraph::uploadTexture(&renderer, tx, graph.imageStore.back());

	auto &posNode   = graph.getVertexAttributeNode("imgui/vertex_attribute");
	auto &posBuffer = graph.bufferNodes[posNode.bufferIdx];
	auto &indexBufferNode = graph.bufferNodes[imguiAssetNode.indexBufferIdx];

	posBuffer.buffers.emplace_back(
	    Buffer(VmaVulkanAllocator{renderer.ctx.vma_allocator},
	           10000 * sizeof(ImDrawVert),
	           vk::BufferUsageFlags(posBuffer.usage),
	           HostVisible::flags));
	posBuffer.bufferRefs.push_back(posBuffer.buffers.back().ref);
	posBuffer.bufferRefs.push_back(posBuffer.buffers.back().ref);

	indexBufferNode.buffers.emplace_back(
	    Buffer(VmaVulkanAllocator{renderer.ctx.vma_allocator},
	           10000 * sizeof(ImDrawIdx),
	           vk::BufferUsageFlags(indexBufferNode.usage),
	           HostVisible::flags));
	indexBufferNode.bufferRefs.push_back(indexBufferNode.buffers.back().ref);
	indexBufferNode.bufferRefs.push_back(indexBufferNode.buffers.back().ref);

	auto &renderPassNode = graph.getRenderPassNode("imgui/imgui");

	renderPassNode.customDraw = [&renderPassNode](
		RenderGraph::Graph *, Renderer *, uint32_t) {};
	ImGui_ImplGlfw_InitForVulkan(window, true);
}

template<typename T>
class Deferred
{
public:
	explicit Deferred(T act) : act_(act) {}
	~Deferred() { act_(); }

private:
	T act_;
};

void renderImGui(RenderGraph::Graph &graph, Renderer &renderer, uint32_t i)
{
	auto &renderPassNode = graph.getRenderPassNode("imgui/imgui");
	auto &pass = renderer.passes[graph.renderPassNodeMap["imgui/imgui"]];
	auto &pipelineNode = graph.getPipelineNode("imgui/imgui");
	auto &pipeline = renderer.graphicsPipelines[pipelineNode.idx];

	auto cmd = renderPassNode.beginSubCommandBuffer(&graph, &renderer, i);
	Deferred destroy_cmd([&cmd](){ cmd.end(); });

	ImGui::Render();
	auto *draw_data = ImGui::GetDrawData();
	assert(draw_data);

	intptr_t fontDescriptorSetIdx =
	    graph.getDescriptorSetNode("imgui/imgui").idx;

	auto &fontDescriptorSet = renderer.descriptorSets[fontDescriptorSetIdx];

    // Avoid rendering when minimized, scale coordinates for retina displays (screen coordinates != framebuffer coordinates)
    int fb_width = (int)(draw_data->DisplaySize.x * draw_data->FramebufferScale.x);
    int fb_height = (int)(draw_data->DisplaySize.y * draw_data->FramebufferScale.y);
    if (fb_width <= 0 || fb_height <= 0 || draw_data->TotalVtxCount == 0)
        return;

    // Create or resize the vertex/index buffers
    size_t vertex_size = draw_data->TotalVtxCount * sizeof(ImDrawVert);
    size_t index_size = draw_data->TotalIdxCount * sizeof(ImDrawIdx);

	auto &imguiAssetNode = graph.getAssetNode("imgui/asset");
	auto &posNode = graph.getVertexAttributeNode("imgui/vertex_attribute");
	auto &posBufferNode   = graph.bufferNodes[posNode.bufferIdx];
	auto &indexBufferNode = graph.bufferNodes[imguiAssetNode.indexBufferIdx];

	if (posBufferNode.buffers[0].ref.size < vertex_size)
		posBufferNode.buffers[0] =
		    VertexBuffer(VmaVulkanAllocator{renderer.ctx.vma_allocator},
		                 vertex_size,
		                 HostVisible::flags);

	if (indexBufferNode.buffers[0].ref.size < index_size)
		indexBufferNode.buffers[0] =
		    IndexBuffer(VmaVulkanAllocator{renderer.ctx.vma_allocator},
		                index_size,
		                HostVisible::flags);

	// Upload vertex/index data into a single contiguous GPU buffer
    {
		BufferMapper vertMapper(*renderer.ctx.dev, posBufferNode.buffers[0]);
		BufferMapper idxMapper(*renderer.ctx.dev, indexBufferNode.buffers[0]);
		ImDrawVert * vtx_dst = (ImDrawVert *)vertMapper.data;
		ImDrawIdx* idx_dst = (ImDrawIdx*)idxMapper.data;
        for (int n = 0; n < draw_data->CmdListsCount; n++)
        {
            const ImDrawList* cmd_list = draw_data->CmdLists[n];
            memcpy(vtx_dst, cmd_list->VtxBuffer.Data, cmd_list->VtxBuffer.Size * sizeof(ImDrawVert));
            memcpy(idx_dst, cmd_list->IdxBuffer.Data, cmd_list->IdxBuffer.Size * sizeof(ImDrawIdx));
            vtx_dst += cmd_list->VtxBuffer.Size;
            idx_dst += cmd_list->IdxBuffer.Size;
        }
    }

    // Will project scissor/clipping rectangles into framebuffer space
    ImVec2 clip_off = draw_data->DisplayPos;         // (0,0) unless using multi-viewports
    ImVec2 clip_scale = draw_data->FramebufferScale; // (1,1) unless using retina display which are often (2,2)

    // Render command lists
    // (Because we merged all buffers into a single one, we maintain our own offset into them)
    int global_vtx_offset = 0;
    int global_idx_offset = 0;

	float scale[2];
	scale[0] = 2.0f / draw_data->DisplaySize.x;
	scale[1] = 2.0f / draw_data->DisplaySize.y;
	float translate[2];
	translate[0] = -1.0f - draw_data->DisplayPos.x * scale[0];
	translate[1] = -1.0f - draw_data->DisplayPos.y * scale[1];
	cmd.pushConstants(*pipeline.pipelineLayout,
	                  vk::ShaderStageFlagBits::eAllGraphics,
	                  sizeof(float) * 0,
	                  sizeof(float) * 2,
	                  scale);
	cmd.pushConstants(*pipeline.pipelineLayout,
	                  vk::ShaderStageFlagBits::eAllGraphics,
	                  sizeof(float) * 2,
	                  sizeof(float) * 2,
	                  translate);

	pipeline.bind(cmd, fb_width, fb_height);
	pipelineNode.bindData(&graph, &renderer, imguiAssetNode, i, cmd);

	pipelineNode.bindDescriptorSets(&graph, &renderer, i, cmd);
	for (int n = 0; n < draw_data->CmdListsCount; n++) {
		const ImDrawList *cmd_list = draw_data->CmdLists[n];
		for (int cmd_i = 0; cmd_i < cmd_list->CmdBuffer.Size; cmd_i++) {
			const ImDrawCmd *pcmd = &cmd_list->CmdBuffer[cmd_i];
			// Project scissor/clipping rectangles into framebuffer space
			ImVec4 clip_rect;
			clip_rect.x = (pcmd->ClipRect.x - clip_off.x) * clip_scale.x;
			clip_rect.y = (pcmd->ClipRect.y - clip_off.y) * clip_scale.y;
			clip_rect.z = (pcmd->ClipRect.z - clip_off.x) * clip_scale.x;
			clip_rect.w = (pcmd->ClipRect.w - clip_off.y) * clip_scale.y;

			if (clip_rect.x < fb_width && clip_rect.y < fb_height &&
			    clip_rect.z >= 0.0f && clip_rect.w >= 0.0f) {
				// Negative offsets are illegal for vkCmdSetScissor
				if (clip_rect.x < 0.0f) clip_rect.x = 0.0f;
				if (clip_rect.y < 0.0f) clip_rect.y = 0.0f;

				// Apply scissor/clipping rectangle
				vk::Rect2D scissor;
				scissor
				    .setOffset({(int32_t)(clip_rect.x), (int32_t)(clip_rect.y)})
				    .setExtent({(uint32_t)(clip_rect.z - clip_rect.x),
				                (uint32_t)(clip_rect.w - clip_rect.y)});
				cmd.setScissor(0, 1, &scissor);

				//update descriptorset
				intptr_t descriptorSetIdx =
					(intptr_t)pcmd->TextureId;
				if (descriptorSetIdx > 0 &&
				    descriptorSetIdx < renderer.descriptorSets.size()) {
					auto &descriptorSet =
					    renderer.descriptorSets[descriptorSetIdx];
					cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
					                       *pipeline.pipelineLayout,
					                       0,
					                       descriptorSet.descriptorSets[i],
					                       {});
				}
				// Draw
				cmd.drawIndexed(pcmd->ElemCount,
				                1,
				                pcmd->IdxOffset + global_idx_offset,
				                pcmd->VtxOffset + global_vtx_offset,
				                0);
				cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
										*pipeline.pipelineLayout,
										0,
										fontDescriptorSet.descriptorSets[i],
										{});
			}
		}
		global_idx_offset += cmd_list->IdxBuffer.Size;
		global_vtx_offset += cmd_list->VtxBuffer.Size;
	}
	renderPassNode.fillCommandBuffer(&graph, &renderer, i);
}
