[Shader:deferred_vertex]
	path = shaders/deferred.vert.spv;

[Shader:deferred_fragment]
	path = shaders/basic_deferred.frag.spv;

[Include:imageplane]
	path = ../rendergraphs/imageplane_module.rg;

[DescriptorSet:deferred]

[Pipeline:deferred]
	assets         = imageplane;
	descriptorsets = deferred;
	shaders        = deferred_vertex:vertex:main deferred_fragment:fragment:main;

[RenderPass:deferred]
	pipelines = deferred;
	outputs   = swapchain;
	depth     = false;
