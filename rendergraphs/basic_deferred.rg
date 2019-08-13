[Asset:scene]
	filepath = $1;

[Asset:imageplane]
	imageplane = true;

[UniformBuffer:mvp]
	size = 192;

[Shader:gbuffer]
	vertex   = shaders/gbuffer.vert.spv;
	fragment = shaders/gbuffer.frag.spv;

[Shader:deferred]
	vertex   = shaders/deferred.vert.spv;
	fragment = shaders/deferred.frag.spv;

[RenderPass:gbuffer]
	asset      = scene;
	ubo        = mvp;
	depth      = true;
	clearcolor = 1 1 1 1;
	cleardepth = 1;
	shader     = gbuffer;
	outputs    = normal:rgba16
	             albedo:rgba8
	             specular:rgba8;

[RenderPass:deferred]
	asset  = imageplane;
	inputs = gbuffer:normal
	         gbuffer:albedo
	         gbuffer:specular;

	outputs = output:present;
	shader  = deferred;
	ubo     = mvp;
	depth   = false;