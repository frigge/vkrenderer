[Include:scene_geoemetry]
	path = ../rendergraphs/geometry_module.rg;

[Include:gbuffer]
	path = ../rendergraphs/basic_gbuffer_module.rg;
	[Pipeline:gbuffer]
		assets = scene;

[Include:rt_shadows]
	path = ../rendergraphs/rt_shadows_module.rg;

[Buffer:settings]
	size = 4;

[DescriptorSet:settings] ubos = settings:allgraphics;

[Shader:deferred_rt_shadows]
	path = shaders/deferred_rt_shadows.frag.spv;

[Include:deferred]
	path = ../rendergraphs/basic_deferred_module.rg;

	[Pipeline:deferred]
		shaders = deferred_vertex:vertex:main
		          deferred_rt_shadows:fragment:main;

	[DescriptorSet:deferred]
		ubos     = mvp:allgraphics;
		textures = gbuffer_normal:allgraphics
		           light_visibility:allgraphics;

	[RenderPass:deferred]
		dependencies = raytracer;
		pipelines    = deferred;
		outputs      = output;

[Include:imgui]
	path = ../rendergraphs/imgui_module.rg;

[RenderPass:imgui]
	dependencies = deferred;