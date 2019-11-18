[Shader:primary_raygen]
	path = shaders/rt_gbuffer.rgen.spv;

[Shader:primary_closesthit]
	path = shaders/rt_gbuffer.rchit.spv;

[Shader:primary_miss]
	path = shaders/rt_gbuffer.rmiss.spv;

[VertexAttribute:position]
	format = rgb32;

[VertexAttribute:normal]
	format = rgb32;

[VertexAttribute:uv]
	format = rg32;

[AccelerationStructure:scene]
	asset = scene;

[Image:rt_gbuffer_position]
	format = rgba16;

[Image:rt_gbuffer_normal]
	format = rgba16;

[DescriptorSet:rt_gbuffer]
	accelerationstructures = scene:raygen;
	storageimages          = rt_gbuffer_position:raygen
						   	 rt_gbuffer_normal:raygen;
	ubos                   = mvp:raygen;

[Pipeline:rt_gbuffer]
	type              = raytracing;
	descriptorsets    = rt_gbuffer;
	assets            = scene;
	shaders           = primary_raygen:raygen:main
	                    # primary_closesthit:closesthit:main
	                    primary_miss:miss:main;
	maxrecursiondepth = 1;

[RenderPass:rt_gbuffer]
	pretransitions = rt_gbuffer_position: shaderreadonlyoptimal -> general
	                 rt_gbuffer_normal:   shaderreadonlyoptimal -> general;
	pipelines = rt_gbuffer;
	posttransitions = rt_gbuffer_position: general -> shaderreadonlyoptimal
	                  rt_gbuffer_normal:   general -> shaderreadonlyoptimal;

[DescriptorSet:output_rt_gbuffer_position]
	textures = rt_gbuffer_position:allgraphics;

[DescriptorSet:output_rt_gbuffer_normal]
	textures = rt_gbuffer_normal:allgraphics;

[DescriptorSet:output]
	textures = rt_gbuffer_position:allgraphics;
