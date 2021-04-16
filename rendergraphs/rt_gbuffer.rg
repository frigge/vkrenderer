[Include:scene_geoemetry]
	path = ../rendergraphs/geometry_module.rg;

[Include:rt_gbuffer]
	path = ../rendergraphs/rt_gbuffer_module.rg;

	[DescriptorSet:rt_gbuffer]
		ubos = mvp:raygen;

[AccelerationStructure:rt_gbuffer]
	asset = scene;

[Buffer:settings]
	size = 4;

[DescriptorSet:settings] ubos = settings:allgraphics;

[Include:deferred]
	path = ../rendergraphs/basic_deferred_module.rg;
	[DescriptorSet:deferred]
		ubos     = mvp;
		textures = rt_gbuffer_normal:allgraphics;

[RenderPass:deferred]
	dependencies = rt_gbuffer;
	outputs      = output;

[Include:imgui]
	path = ../rendergraphs/imgui_module.rg;

[RenderPass:imgui]
	dependencies = deferred;