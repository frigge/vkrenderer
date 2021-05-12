[Include:scene_geoemetry]
	path = ../rendergraphs/geometry_module.rg;

[Include:gbuffer]
	path = ../rendergraphs/basic_gbuffer_module.rg;

	[DescriptorSet:gbuffer]
		ubos = mvp;

	[Pipeline:gbuffer]
		assets = scene;

[Buffer:settings]
	size = 4;

[DescriptorSet:settings] ubos = settings:allgraphics;

[Include:deferred]
	path = ../rendergraphs/basic_deferred_module.rg;
	[DescriptorSet:deferred]
		ubos     = mvp:allgraphics;
		textures = gbuffer_normal:allgraphics;

[RenderPass:deferred]
	outputs = output;

[Include:imgui]
	path = ../rendergraphs/imgui_module.rg;

[RenderPass:imgui]
	dependencies = deferred;