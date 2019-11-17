[VertexAttribute:imageplane_position]
	format = rgb32;
	data   = -1,  1, 0,
		      1,  1, 0,
		      1, -1, 0,
		     -1, -1, 0;

[VertexAttribute:imageplane_uv]
	format = rg32;
    data =  0, 1, 1, 1, 1, 0, 0, 0;

[Asset:imageplane]
	attributes = imageplane_position imageplane_uv;
	indices    = 0, 1, 2, 2, 3, 0;