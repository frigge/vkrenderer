#include "renderer.h"
#include "rendergraph.h"
#include "texture.h"
#include "defer.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"

#include "imgui_vkrenderer.h"

void newFrame()
{
	ImGui_ImplGlfw_NewFrame();
}

extern "C" {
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
	ImGui::GetIO().Fonts->AddFontFromFileTTF("../lib/imgui/misc/fonts/Roboto-Medium.ttf", 32);

	unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

	Texture tx(width, height, VK_FORMAT_R8G8B8A8_UNORM);
	std::memcpy(tx.data(), pixels, tx.size());
	auto &   imguiAssetNode        = graph.getAssetNode("imgui/asset");
	auto &   fontImageNode         = graph.getImageNode("imgui/fonts");
	auto &   fontDescriptorSetNode = graph.getDescriptorSetNode("imgui/imgui");
	intptr_t fontDescriptorSetNodeIdx = graph.descriptorSetNodeMap["imgui/imgui"];

	fontImageNode.width  = width;
	fontImageNode.height = height;

	fontImageNode.create(&graph, &renderer);
	// fontDescriptorSetNode.init(&graph, &renderer);

	io.Fonts->TexID = (ImTextureID)fontDescriptorSetNodeIdx;
	RenderGraph::uploadTexture(&renderer, tx, fontImageNode.getImage(), false);

	auto &posNode   = graph.getVertexAttributeNode("imgui/vertex_attribute");
	auto &posBuffer = graph.bufferNodes[posNode.bufferIdx];
	auto &indexBufferNode = graph.bufferNodes[imguiAssetNode.indexBufferIdx];

	for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
		posBuffer.buffers.add(
		    Buffer(VmaBufferAllocation{renderer.ctx.vma_allocator},
		           sizeof(ImDrawVert),
		           vk::BufferUsageFlags(posBuffer.usage),
		           HostVisible::flags));
		posBuffer.bufferRefs.add(posBuffer.buffers.last().ref);

		indexBufferNode.buffers.add(
		    Buffer(VmaBufferAllocation{renderer.ctx.vma_allocator},
		           sizeof(ImDrawIdx),
		           vk::BufferUsageFlags(indexBufferNode.usage),
		           HostVisible::flags));
		indexBufferNode.bufferRefs.add(indexBufferNode.buffers.last().ref);
	}

	auto &renderPassNode = graph.getRenderPassNode("imgui/imgui");

	ImGui_ImplGlfw_InitForVulkan(window, true);
}
}

void renderImGui(RenderGraph::Graph &graph, Renderer &renderer)
{
 	auto &renderPassNode = graph.getRenderPassNode("imgui/imgui");
	auto &pass = renderer.passes[graph.renderPassNodeMap["imgui/imgui"]];
	auto &pipelineNode = graph.getPipelineNode("imgui/imgui");
	auto &pipeline = renderer.graphicsPipelines[pipelineNode.idx];

	pass.invalidate();
	auto     cmd = pass.beginSubCommandBuffer();
	Deferred destroy_cmd([&cmd]() { CHECK_VK_ERROR(cmd.end()); });

	ImGui::Render();
	auto *draw_data = ImGui::GetDrawData();
	assert(draw_data);

	auto &fontDescriptorSetNode = graph.getDescriptorSetNode("imgui/imgui");
	auto &fontDescriptorSet =
	    renderer.descriptorSets[fontDescriptorSetNode.idx];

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

	// TODO: does this need to happen for other swapchains as well KARL
	// no.. ImGUI is only used on first window

	if (posBufferNode.getBuffer().ref.size < vertex_size) {
		posBufferNode.size = vertex_size;
		uint32_t bufferIdx =
		    renderer.currentSwapchainImages[0] % posBufferNode.buffers.size();
		posBufferNode.buffers[bufferIdx] =
		    VertexBuffer(VmaBufferAllocation{renderer.ctx.vma_allocator},
		                 vertex_size,
		                 HostVisible::flags);
		posBufferNode.bufferRefs[bufferIdx] =
		    posBufferNode.buffers[bufferIdx].ref;
	}

	if (indexBufferNode.getBuffer().ref.size < index_size) {
		uint32_t bufferIdx = renderer.currentSwapchainImages[0] %
		                     indexBufferNode.buffers.size();
		indexBufferNode.size = index_size;
		indexBufferNode.buffers[bufferIdx] =
		    IndexBuffer(VmaBufferAllocation{renderer.ctx.vma_allocator},
		                index_size,
		                HostVisible::flags);
		indexBufferNode.bufferRefs[bufferIdx] =
		    indexBufferNode.buffers[bufferIdx].ref;
	}

	// Upload vertex/index data into a single contiguous GPU buffer
	{
		BufferMapper vertMapper(posBufferNode.getBuffer());
		BufferMapper idxMapper(indexBufferNode.getBuffer());
		ImDrawVert  *vtx_dst = (ImDrawVert *)vertMapper.data;
		ImDrawIdx   *idx_dst = (ImDrawIdx *)idxMapper.data;
		for (int n = 0; n < draw_data->CmdListsCount; n++) {
			const ImDrawList *cmd_list = draw_data->CmdLists[n];
			memcpy(vtx_dst,
			       cmd_list->VtxBuffer.Data,
			       cmd_list->VtxBuffer.Size * sizeof(ImDrawVert));
			memcpy(idx_dst,
			       cmd_list->IdxBuffer.Data,
			       cmd_list->IdxBuffer.Size * sizeof(ImDrawIdx));
			vtx_dst += cmd_list->VtxBuffer.Size;
			idx_dst += cmd_list->IdxBuffer.Size;
		}
	}

	// Will project scissor/clipping rectangles into framebuffer space
	ImVec2 clip_off =
	    draw_data->DisplayPos;  // (0,0) unless using multi-viewports
	ImVec2 clip_scale =
	    draw_data->FramebufferScale;  // (1,1) unless using retina display which
	                                  // are often (2,2)

	// Render command lists
	// (Because we merged all buffers into a single one, we maintain our own
	// offset into them)
	int global_vtx_offset = 0;
	int global_idx_offset = 0;

	float scale[2];
	scale[0] = 2.0f / draw_data->DisplaySize.x;
	scale[1] = 2.0f / draw_data->DisplaySize.y;
	float translate[2];
	translate[0] = -1.0f - draw_data->DisplayPos.x * scale[0];
	translate[1] = -1.0f - draw_data->DisplayPos.y * scale[1];
	cmd.pushConstants(pipeline.pipelineLayout,
	                  vk::ShaderStageFlagBits::eAllGraphics,
	                  sizeof(float) * 0,
	                  sizeof(float) * 2,
	                  scale);
	cmd.pushConstants(pipeline.pipelineLayout,
	                  vk::ShaderStageFlagBits::eAllGraphics,
	                  sizeof(float) * 2,
	                  sizeof(float) * 2,
	                  translate);

	pipeline.viewports[0].setWidth(fb_width).setHeight(fb_height);
	pipeline.bind(cmd);
	imguiAssetNode.bindAttributes(&graph, &renderer, cmd);

	pipelineNode.bindDescriptorSets(&graph, &renderer, cmd);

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
				intptr_t descriptorSetNodeIdx =
					(intptr_t)pcmd->TextureId;
				if (descriptorSetNodeIdx >= 0 &&
				    descriptorSetNodeIdx < graph.descriptorSetNodes.size()) {
					auto &descriptorSetNode =
					    graph.descriptorSetNodes[descriptorSetNodeIdx];

					descriptorSetNode.bind(
					    cmd, &graph, &renderer, &pipeline, 0);
				}
				// Draw
				cmd.drawIndexed(pcmd->ElemCount,
				                1,
				                pcmd->IdxOffset + global_idx_offset,
				                pcmd->VtxOffset + global_vtx_offset,
				                0);
				fontDescriptorSetNode.bind(
				    cmd, &graph, &renderer, &pipeline, 0);
			}
		}
		global_idx_offset += cmd_list->IdxBuffer.Size;
		global_vtx_offset += cmd_list->VtxBuffer.Size;
	}
}
