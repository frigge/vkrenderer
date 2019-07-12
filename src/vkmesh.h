#pragma once

#include "buffer.h"

struct VkMesh
{
	VertexBuffer posBuffer;
	VertexBuffer normalBuffer;
	VertexBuffer coordBuffer;
	IndexBuffer  indexBuffer;
};
