[Buffer:mvp]
	size = 192;

[VertexAttribute:position]
	format = rgb32;

[VertexAttribute:normal]
	format = rgb32;

[VertexAttribute:uv]
	format = rgb32;

[Asset:scene]
	attributes = position normal uv;

[Shader:forward_vert]
	path = shaders/diffuse_forward.vert.spv;

[Shader:forward_frag]
	path = shaders/diffuse_forward.frag.spv;

[DescriptorSet:forward]
	ubos = mvp;

[Pipeline:forward]
	assets          = scene;
	descriptorsets  = forward;
	shaders         = forward_vert:vertex:main forward_frag:fragment:main;

[RenderPass:forward]
	pipelines      = forward;
	depth          = true;
	clearcolor     = 0.5 0.5 0.5 1.0;
	cleardepth     = 1;
	outputs        = swapchain;