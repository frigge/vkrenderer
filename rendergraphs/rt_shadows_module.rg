[Buffer:mvp]
	size = 192;

[Shader:shadow_raygen]
	path = shaders/raygen.rgen.spv;

[Shader:shadow_anyhit]
	path = shaders/anyhit.rahit.spv;

[Shader:shadow_miss]
	path = shaders/miss.rmiss.spv;

[AccelerationStructure:scene]
	asset = scene;

[Image:light_visibility]
	format = rgba8;

[Include:basic_gbuffer_module]
	path = ../rendergraphs/basic_gbuffer_module.rg;
	[DescriptorSet:gbuffer]
		ubos = mvp:allgraphics;

[DescriptorSet:raytracing]
	accelerationstructures = scene:raygen;
	textures               = gbuffer_position:raygen
	                         gbuffer_normal:raygen;
	storageimages          = light_visibility:raygen;

[Pipeline:raytracer]
	type              = raytracing;
	descriptorsets    = raytracing;
	assets            = scene;
	shaders           = shadow_raygen:raygen:main
	                    shadow_anyhit:anyhit:main
	                    shadow_miss:miss:main;
	maxrecursiondepth = 10;

[RenderPass:raytracer]
	pretransitions  = light_visibility: shaderreadonlyoptimal -> general;
	posttransitions = light_visibility: general -> shaderreadonlyoptimal;
	pipelines = raytracer;

#just for debugging
[DescriptorSet:output_normal]
	textures = gbuffer_normal:allgraphics;

[DescriptorSet:output_position]
	textures = gbuffer_position:allgraphics;

[DescriptorSet:output_light_visibility]
	textures = light_visibility:allgraphics;