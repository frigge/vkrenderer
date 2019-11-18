[Shader:imgui_vert]
	path = shaders/imgui.vert.spv;

[Shader:imgui_frag]
	path = shaders/imgui.frag.spv;

[VertexAttribute:vertex]
	format = rg32 rg32 rgba8;

[Asset:imgui]
	attributes = vertex;
	indextype = uint16;

[Image:imguifonts]
	format               = rgba8;
	transfer_destination = true;

[DescriptorSet:imgui]
	textures = imguifonts;

[Pipeline:imgui]
	assets              = imgui;
	shaders             = imgui_vert:vertex:main imgui_frag:fragment:main;
	descriptorsets      = imgui;
	pushconstants       = 16; #(vec2, vec2) => 4 * sizeof(float) = 4 * 4
	color_blend_factors = src_alpha one_minus_src_alpha;
	alpha_blend_factors = one_minus_src_alpha zero;

[RenderPass:imgui]
	pipelines  = imgui;
	clearcolor = 0 0 0 0;
	depth      = false;
	outputs    = swapchain;

[Image:output]
	format = rgba8;

[DescriptorSet:output] textures = output:allgraphics;
