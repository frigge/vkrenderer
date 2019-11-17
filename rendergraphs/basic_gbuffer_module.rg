[Shader:gbuffer_vertex]
	path = shaders/gbuffer.vert.spv;

[Shader:gbuffer_fragment]
	path = shaders/gbuffer.frag.spv;

[Image:gbuffer_normal]
	format = rgba16;

[Image:gbuffer_position]
	format = rgba16;

[DescriptorSet:gbuffer]

[Pipeline:gbuffer]
	descriptorsets = gbuffer;
	shaders        = gbuffer_vertex:vertex:main
	                 gbuffer_fragment:fragment:main;

[RenderPass:gbuffer]
	pipelines  = gbuffer;
	depth      = true;
	clearcolor = 0 0 0 0;
	cleardepth = 1;
	outputs    = gbuffer_position gbuffer_normal;

#debugging outputs
[DescriptorSet:output_normal]
	textures = gbuffer_normal:allgraphics;

[DescriptorSet:output_position]
	textures = gbuffer_position:allgraphics;
