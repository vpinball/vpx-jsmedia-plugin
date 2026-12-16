static const EnumEntry kAddressMode[] = {
   { "clamp-to-edge", (uint32_t)WGPUAddressMode_ClampToEdge },
   { "repeat", (uint32_t)WGPUAddressMode_Repeat },
   { "mirror-repeat", (uint32_t)WGPUAddressMode_MirrorRepeat },
   { nullptr, 0 }
};

static const EnumEntry kBlendFactor[] = {
   { "zero", (uint32_t)WGPUBlendFactor_Zero },
   { "one", (uint32_t)WGPUBlendFactor_One },
   { "src", (uint32_t)WGPUBlendFactor_Src },
   { "one-minus-src", (uint32_t)WGPUBlendFactor_OneMinusSrc },
   { "src-alpha", (uint32_t)WGPUBlendFactor_SrcAlpha },
   { "one-minus-src-alpha", (uint32_t)WGPUBlendFactor_OneMinusSrcAlpha },
   { "dst", (uint32_t)WGPUBlendFactor_Dst },
   { "one-minus-dst", (uint32_t)WGPUBlendFactor_OneMinusDst },
   { "dst-alpha", (uint32_t)WGPUBlendFactor_DstAlpha },
   { "one-minus-dst-alpha", (uint32_t)WGPUBlendFactor_OneMinusDstAlpha },
   { "src-alpha-saturated", (uint32_t)WGPUBlendFactor_SrcAlphaSaturated },
   { "constant", (uint32_t)WGPUBlendFactor_Constant },
   { "one-minus-constant", (uint32_t)WGPUBlendFactor_OneMinusConstant },
   { "src1", (uint32_t)WGPUBlendFactor_Src1 },
   { "one-minus-src1", (uint32_t)WGPUBlendFactor_OneMinusSrc1 },
   { "src1-alpha", (uint32_t)WGPUBlendFactor_Src1Alpha },
   { "one-minus-src1-alpha", (uint32_t)WGPUBlendFactor_OneMinusSrc1Alpha },
   { nullptr, 0 }
};

static const EnumEntry kBlendOperation[] = {
   { "add", (uint32_t)WGPUBlendOperation_Add },
   { "subtract", (uint32_t)WGPUBlendOperation_Subtract },
   { "reverse-subtract", (uint32_t)WGPUBlendOperation_ReverseSubtract },
   { "min", (uint32_t)WGPUBlendOperation_Min },
   { "max", (uint32_t)WGPUBlendOperation_Max },
   { nullptr, 0 }
};

static const EnumEntry kBufferBindingType[] = {
   { "binding-not-used", (uint32_t)WGPUBufferBindingType_BindingNotUsed },
   { "uniform", (uint32_t)WGPUBufferBindingType_Uniform },
   { "storage", (uint32_t)WGPUBufferBindingType_Storage },
   { "read-only-storage", (uint32_t)WGPUBufferBindingType_ReadOnlyStorage },
   { nullptr, 0 }
};

static const EnumEntry kCompareFunction[] = {
   { "never", (uint32_t)WGPUCompareFunction_Never },
   { "less", (uint32_t)WGPUCompareFunction_Less },
   { "equal", (uint32_t)WGPUCompareFunction_Equal },
   { "less-equal", (uint32_t)WGPUCompareFunction_LessEqual },
   { "greater", (uint32_t)WGPUCompareFunction_Greater },
   { "not-equal", (uint32_t)WGPUCompareFunction_NotEqual },
   { "greater-equal", (uint32_t)WGPUCompareFunction_GreaterEqual },
   { "always", (uint32_t)WGPUCompareFunction_Always },
   { nullptr, 0 }
};

static const EnumEntry kCullMode[] = {
   { "none", (uint32_t)WGPUCullMode_None },
   { "front", (uint32_t)WGPUCullMode_Front },
   { "back", (uint32_t)WGPUCullMode_Back },
   { nullptr, 0 }
};

static const EnumEntry kFeatureName[] = {
   { "core-features-and-limits", (uint32_t)WGPUFeatureName_CoreFeaturesAndLimits },
   { "depth-clip-control", (uint32_t)WGPUFeatureName_DepthClipControl },
   { "depth32float-stencil8", (uint32_t)WGPUFeatureName_Depth32FloatStencil8 },
   { "texture-compression-bc", (uint32_t)WGPUFeatureName_TextureCompressionBC },
   { "texture-compression-bc-sliced-3d", (uint32_t)WGPUFeatureName_TextureCompressionBCSliced3D },
   { "texture-compression-etc2", (uint32_t)WGPUFeatureName_TextureCompressionETC2 },
   { "texture-compression-astc", (uint32_t)WGPUFeatureName_TextureCompressionASTC },
   { "texture-compression-astc-sliced-3d", (uint32_t)WGPUFeatureName_TextureCompressionASTCSliced3D },
   { "timestamp-query", (uint32_t)WGPUFeatureName_TimestampQuery },
   { "indirect-first-instance", (uint32_t)WGPUFeatureName_IndirectFirstInstance },
   { "shader-f16", (uint32_t)WGPUFeatureName_ShaderF16 },
   { "rg11b10ufloat-renderable", (uint32_t)WGPUFeatureName_RG11B10UfloatRenderable },
   { "bgra8unorm-storage", (uint32_t)WGPUFeatureName_BGRA8UnormStorage },
   { "float32-filterable", (uint32_t)WGPUFeatureName_Float32Filterable },
   { "float32-blendable", (uint32_t)WGPUFeatureName_Float32Blendable },
   { "clip-distances", (uint32_t)WGPUFeatureName_ClipDistances },
   { "dual-source-blending", (uint32_t)WGPUFeatureName_DualSourceBlending },
   { "subgroups", (uint32_t)WGPUFeatureName_Subgroups },
   { "texture-formats-tier1", (uint32_t)WGPUFeatureName_TextureFormatsTier1 },
   { "texture-formats-tier2", (uint32_t)WGPUFeatureName_TextureFormatsTier2 },
   { "primitive-index", (uint32_t)WGPUFeatureName_PrimitiveIndex },
   { "texture-component-swizzle", (uint32_t)WGPUFeatureName_TextureComponentSwizzle },
   { nullptr, 0 }
};

static const EnumEntry kFilterMode[] = {
   { "nearest", (uint32_t)WGPUFilterMode_Nearest },
   { "linear", (uint32_t)WGPUFilterMode_Linear },
   { nullptr, 0 }
};

static const EnumEntry kFrontFace[] = {
   { "ccw", (uint32_t)WGPUFrontFace_CCW },
   { "cw", (uint32_t)WGPUFrontFace_CW },
   { nullptr, 0 }
};

static const EnumEntry kIndexFormat[] = {
   { "uint16", (uint32_t)WGPUIndexFormat_Uint16 },
   { "uint32", (uint32_t)WGPUIndexFormat_Uint32 },
   { nullptr, 0 }
};

static const EnumEntry kLoadOp[] = {
   { "load", (uint32_t)WGPULoadOp_Load },
   { "clear", (uint32_t)WGPULoadOp_Clear },
   { nullptr, 0 }
};

static const EnumEntry kMipmapFilterMode[] = {
   { "nearest", (uint32_t)WGPUMipmapFilterMode_Nearest },
   { "linear", (uint32_t)WGPUMipmapFilterMode_Linear },
   { nullptr, 0 }
};

static const EnumEntry kPowerPreference[] = {
   { "low-power", (uint32_t)WGPUPowerPreference_LowPower },
   { "high-performance", (uint32_t)WGPUPowerPreference_HighPerformance },
   { nullptr, 0 }
};

static const EnumEntry kPrimitiveTopology[] = {
   { "point-list", (uint32_t)WGPUPrimitiveTopology_PointList },
   { "line-list", (uint32_t)WGPUPrimitiveTopology_LineList },
   { "line-strip", (uint32_t)WGPUPrimitiveTopology_LineStrip },
   { "triangle-list", (uint32_t)WGPUPrimitiveTopology_TriangleList },
   { "triangle-strip", (uint32_t)WGPUPrimitiveTopology_TriangleStrip },
   { nullptr, 0 }
};

static const EnumEntry kQueryType[] = {
   { "occlusion", (uint32_t)WGPUQueryType_Occlusion },
   { "timestamp", (uint32_t)WGPUQueryType_Timestamp },
   { nullptr, 0 }
};

static const EnumEntry kSamplerBindingType[] = {
   { "binding-not-used", (uint32_t)WGPUSamplerBindingType_BindingNotUsed },
   { "filtering", (uint32_t)WGPUSamplerBindingType_Filtering },
   { "non-filtering", (uint32_t)WGPUSamplerBindingType_NonFiltering },
   { "comparison", (uint32_t)WGPUSamplerBindingType_Comparison },
   { nullptr, 0 }
};

static const EnumEntry kStencilOperation[] = {
   { "keep", (uint32_t)WGPUStencilOperation_Keep },
   { "zero", (uint32_t)WGPUStencilOperation_Zero },
   { "replace", (uint32_t)WGPUStencilOperation_Replace },
   { "invert", (uint32_t)WGPUStencilOperation_Invert },
   { "increment-clamp", (uint32_t)WGPUStencilOperation_IncrementClamp },
   { "decrement-clamp", (uint32_t)WGPUStencilOperation_DecrementClamp },
   { "increment-wrap", (uint32_t)WGPUStencilOperation_IncrementWrap },
   { "decrement-wrap", (uint32_t)WGPUStencilOperation_DecrementWrap },
   { nullptr, 0 }
};

static const EnumEntry kStorageTextureAccess[] = {
   { "binding-not-used", (uint32_t)WGPUStorageTextureAccess_BindingNotUsed },
   { "write-only", (uint32_t)WGPUStorageTextureAccess_WriteOnly },
   { "read-only", (uint32_t)WGPUStorageTextureAccess_ReadOnly },
   { "read-write", (uint32_t)WGPUStorageTextureAccess_ReadWrite },
   { nullptr, 0 }
};

static const EnumEntry kStoreOp[] = {
   { "store", (uint32_t)WGPUStoreOp_Store },
   { "discard", (uint32_t)WGPUStoreOp_Discard },
   { nullptr, 0 }
};

static const EnumEntry kTextureAspect[] = {
   { "all", (uint32_t)WGPUTextureAspect_All },
   { "stencil-only", (uint32_t)WGPUTextureAspect_StencilOnly },
   { "depth-only", (uint32_t)WGPUTextureAspect_DepthOnly },
   { nullptr, 0 }
};

static const EnumEntry kTextureDimension[] = {
   { "1d", (uint32_t)WGPUTextureDimension_1D },
   { "2d", (uint32_t)WGPUTextureDimension_2D },
   { "3d", (uint32_t)WGPUTextureDimension_3D },
   { nullptr, 0 }
};

static const EnumEntry kTextureFormat[] = {
   { "r8unorm", (uint32_t)WGPUTextureFormat_R8Unorm },
   { "r8snorm", (uint32_t)WGPUTextureFormat_R8Snorm },
   { "r8uint", (uint32_t)WGPUTextureFormat_R8Uint },
   { "r8sint", (uint32_t)WGPUTextureFormat_R8Sint },
   { "r16unorm", (uint32_t)WGPUTextureFormat_R16Unorm },
   { "r16snorm", (uint32_t)WGPUTextureFormat_R16Snorm },
   { "r16uint", (uint32_t)WGPUTextureFormat_R16Uint },
   { "r16sint", (uint32_t)WGPUTextureFormat_R16Sint },
   { "r16float", (uint32_t)WGPUTextureFormat_R16Float },
   { "rg8unorm", (uint32_t)WGPUTextureFormat_RG8Unorm },
   { "rg8snorm", (uint32_t)WGPUTextureFormat_RG8Snorm },
   { "rg8uint", (uint32_t)WGPUTextureFormat_RG8Uint },
   { "rg8sint", (uint32_t)WGPUTextureFormat_RG8Sint },
   { "r32float", (uint32_t)WGPUTextureFormat_R32Float },
   { "r32uint", (uint32_t)WGPUTextureFormat_R32Uint },
   { "r32sint", (uint32_t)WGPUTextureFormat_R32Sint },
   { "rg16unorm", (uint32_t)WGPUTextureFormat_RG16Unorm },
   { "rg16snorm", (uint32_t)WGPUTextureFormat_RG16Snorm },
   { "rg16uint", (uint32_t)WGPUTextureFormat_RG16Uint },
   { "rg16sint", (uint32_t)WGPUTextureFormat_RG16Sint },
   { "rg16float", (uint32_t)WGPUTextureFormat_RG16Float },
   { "rgba8unorm", (uint32_t)WGPUTextureFormat_RGBA8Unorm },
   { "rgba8unorm-srgb", (uint32_t)WGPUTextureFormat_RGBA8UnormSrgb },
   { "rgba8snorm", (uint32_t)WGPUTextureFormat_RGBA8Snorm },
   { "rgba8uint", (uint32_t)WGPUTextureFormat_RGBA8Uint },
   { "rgba8sint", (uint32_t)WGPUTextureFormat_RGBA8Sint },
   { "bgra8unorm", (uint32_t)WGPUTextureFormat_BGRA8Unorm },
   { "bgra8unorm-srgb", (uint32_t)WGPUTextureFormat_BGRA8UnormSrgb },
   { "rgb10a2uint", (uint32_t)WGPUTextureFormat_RGB10A2Uint },
   { "rgb10a2unorm", (uint32_t)WGPUTextureFormat_RGB10A2Unorm },
   { "rg11b10ufloat", (uint32_t)WGPUTextureFormat_RG11B10Ufloat },
   { "rgb9e5ufloat", (uint32_t)WGPUTextureFormat_RGB9E5Ufloat },
   { "rg32float", (uint32_t)WGPUTextureFormat_RG32Float },
   { "rg32uint", (uint32_t)WGPUTextureFormat_RG32Uint },
   { "rg32sint", (uint32_t)WGPUTextureFormat_RG32Sint },
   { "rgba16unorm", (uint32_t)WGPUTextureFormat_RGBA16Unorm },
   { "rgba16snorm", (uint32_t)WGPUTextureFormat_RGBA16Snorm },
   { "rgba16uint", (uint32_t)WGPUTextureFormat_RGBA16Uint },
   { "rgba16sint", (uint32_t)WGPUTextureFormat_RGBA16Sint },
   { "rgba16float", (uint32_t)WGPUTextureFormat_RGBA16Float },
   { "rgba32float", (uint32_t)WGPUTextureFormat_RGBA32Float },
   { "rgba32uint", (uint32_t)WGPUTextureFormat_RGBA32Uint },
   { "rgba32sint", (uint32_t)WGPUTextureFormat_RGBA32Sint },
   { "stencil8", (uint32_t)WGPUTextureFormat_Stencil8 },
   { "depth16unorm", (uint32_t)WGPUTextureFormat_Depth16Unorm },
   { "depth24plus", (uint32_t)WGPUTextureFormat_Depth24Plus },
   { "depth24plus-stencil8", (uint32_t)WGPUTextureFormat_Depth24PlusStencil8 },
   { "depth32float", (uint32_t)WGPUTextureFormat_Depth32Float },
   { "depth32float-stencil8", (uint32_t)WGPUTextureFormat_Depth32FloatStencil8 },
   { "bc1-rgba-unorm", (uint32_t)WGPUTextureFormat_BC1RGBAUnorm },
   { "bc1-rgba-unorm-srgb", (uint32_t)WGPUTextureFormat_BC1RGBAUnormSrgb },
   { "bc2-rgba-unorm", (uint32_t)WGPUTextureFormat_BC2RGBAUnorm },
   { "bc2-rgba-unorm-srgb", (uint32_t)WGPUTextureFormat_BC2RGBAUnormSrgb },
   { "bc3-rgba-unorm", (uint32_t)WGPUTextureFormat_BC3RGBAUnorm },
   { "bc3-rgba-unorm-srgb", (uint32_t)WGPUTextureFormat_BC3RGBAUnormSrgb },
   { "bc4-r-unorm", (uint32_t)WGPUTextureFormat_BC4RUnorm },
   { "bc4-r-snorm", (uint32_t)WGPUTextureFormat_BC4RSnorm },
   { "bc5-rg-unorm", (uint32_t)WGPUTextureFormat_BC5RGUnorm },
   { "bc5-rg-snorm", (uint32_t)WGPUTextureFormat_BC5RGSnorm },
   { "bc6h-rgb-ufloat", (uint32_t)WGPUTextureFormat_BC6HRGBUfloat },
   { "bc6h-rgb-float", (uint32_t)WGPUTextureFormat_BC6HRGBFloat },
   { "bc7-rgba-unorm", (uint32_t)WGPUTextureFormat_BC7RGBAUnorm },
   { "bc7-rgba-unorm-srgb", (uint32_t)WGPUTextureFormat_BC7RGBAUnormSrgb },
   { "etc2-rgb8unorm", (uint32_t)WGPUTextureFormat_ETC2RGB8Unorm },
   { "etc2-rgb8unorm-srgb", (uint32_t)WGPUTextureFormat_ETC2RGB8UnormSrgb },
   { "etc2-rgb8a1unorm", (uint32_t)WGPUTextureFormat_ETC2RGB8A1Unorm },
   { "etc2-rgb8a1unorm-srgb", (uint32_t)WGPUTextureFormat_ETC2RGB8A1UnormSrgb },
   { "etc2-rgba8unorm", (uint32_t)WGPUTextureFormat_ETC2RGBA8Unorm },
   { "etc2-rgba8unorm-srgb", (uint32_t)WGPUTextureFormat_ETC2RGBA8UnormSrgb },
   { "eac-r11unorm", (uint32_t)WGPUTextureFormat_EACR11Unorm },
   { "eac-r11snorm", (uint32_t)WGPUTextureFormat_EACR11Snorm },
   { "eac-rg11unorm", (uint32_t)WGPUTextureFormat_EACRG11Unorm },
   { "eac-rg11snorm", (uint32_t)WGPUTextureFormat_EACRG11Snorm },
   { "astc-4x4-unorm", (uint32_t)WGPUTextureFormat_ASTC4x4Unorm },
   { "astc-4x4-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC4x4UnormSrgb },
   { "astc-5x4-unorm", (uint32_t)WGPUTextureFormat_ASTC5x4Unorm },
   { "astc-5x4-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC5x4UnormSrgb },
   { "astc-5x5-unorm", (uint32_t)WGPUTextureFormat_ASTC5x5Unorm },
   { "astc-5x5-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC5x5UnormSrgb },
   { "astc-6x5-unorm", (uint32_t)WGPUTextureFormat_ASTC6x5Unorm },
   { "astc-6x5-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC6x5UnormSrgb },
   { "astc-6x6-unorm", (uint32_t)WGPUTextureFormat_ASTC6x6Unorm },
   { "astc-6x6-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC6x6UnormSrgb },
   { "astc-8x5-unorm", (uint32_t)WGPUTextureFormat_ASTC8x5Unorm },
   { "astc-8x5-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC8x5UnormSrgb },
   { "astc-8x6-unorm", (uint32_t)WGPUTextureFormat_ASTC8x6Unorm },
   { "astc-8x6-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC8x6UnormSrgb },
   { "astc-8x8-unorm", (uint32_t)WGPUTextureFormat_ASTC8x8Unorm },
   { "astc-8x8-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC8x8UnormSrgb },
   { "astc-10x5-unorm", (uint32_t)WGPUTextureFormat_ASTC10x5Unorm },
   { "astc-10x5-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC10x5UnormSrgb },
   { "astc-10x6-unorm", (uint32_t)WGPUTextureFormat_ASTC10x6Unorm },
   { "astc-10x6-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC10x6UnormSrgb },
   { "astc-10x8-unorm", (uint32_t)WGPUTextureFormat_ASTC10x8Unorm },
   { "astc-10x8-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC10x8UnormSrgb },
   { "astc-10x10-unorm", (uint32_t)WGPUTextureFormat_ASTC10x10Unorm },
   { "astc-10x10-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC10x10UnormSrgb },
   { "astc-12x10-unorm", (uint32_t)WGPUTextureFormat_ASTC12x10Unorm },
   { "astc-12x10-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC12x10UnormSrgb },
   { "astc-12x12-unorm", (uint32_t)WGPUTextureFormat_ASTC12x12Unorm },
   { "astc-12x12-unorm-srgb", (uint32_t)WGPUTextureFormat_ASTC12x12UnormSrgb },
   { nullptr, 0 }
};

static const EnumEntry kTextureSampleType[] = {
   { "binding-not-used", (uint32_t)WGPUTextureSampleType_BindingNotUsed },
   { "float", (uint32_t)WGPUTextureSampleType_Float },
   { "unfilterable-float", (uint32_t)WGPUTextureSampleType_UnfilterableFloat },
   { "depth", (uint32_t)WGPUTextureSampleType_Depth },
   { "sint", (uint32_t)WGPUTextureSampleType_Sint },
   { "uint", (uint32_t)WGPUTextureSampleType_Uint },
   { nullptr, 0 }
};

static const EnumEntry kTextureViewDimension[] = {
   { "1d", (uint32_t)WGPUTextureViewDimension_1D },
   { "2d", (uint32_t)WGPUTextureViewDimension_2D },
   { "2d-array", (uint32_t)WGPUTextureViewDimension_2DArray },
   { "cube", (uint32_t)WGPUTextureViewDimension_Cube },
   { "cube-array", (uint32_t)WGPUTextureViewDimension_CubeArray },
   { "3d", (uint32_t)WGPUTextureViewDimension_3D },
   { nullptr, 0 }
};

static const EnumEntry kVertexFormat[] = {
   { "uint8", (uint32_t)WGPUVertexFormat_Uint8 },
   { "uint8x2", (uint32_t)WGPUVertexFormat_Uint8x2 },
   { "uint8x4", (uint32_t)WGPUVertexFormat_Uint8x4 },
   { "sint8", (uint32_t)WGPUVertexFormat_Sint8 },
   { "sint8x2", (uint32_t)WGPUVertexFormat_Sint8x2 },
   { "sint8x4", (uint32_t)WGPUVertexFormat_Sint8x4 },
   { "unorm8", (uint32_t)WGPUVertexFormat_Unorm8 },
   { "unorm8x2", (uint32_t)WGPUVertexFormat_Unorm8x2 },
   { "unorm8x4", (uint32_t)WGPUVertexFormat_Unorm8x4 },
   { "snorm8", (uint32_t)WGPUVertexFormat_Snorm8 },
   { "snorm8x2", (uint32_t)WGPUVertexFormat_Snorm8x2 },
   { "snorm8x4", (uint32_t)WGPUVertexFormat_Snorm8x4 },
   { "uint16", (uint32_t)WGPUVertexFormat_Uint16 },
   { "uint16x2", (uint32_t)WGPUVertexFormat_Uint16x2 },
   { "uint16x4", (uint32_t)WGPUVertexFormat_Uint16x4 },
   { "sint16", (uint32_t)WGPUVertexFormat_Sint16 },
   { "sint16x2", (uint32_t)WGPUVertexFormat_Sint16x2 },
   { "sint16x4", (uint32_t)WGPUVertexFormat_Sint16x4 },
   { "unorm16", (uint32_t)WGPUVertexFormat_Unorm16 },
   { "unorm16x2", (uint32_t)WGPUVertexFormat_Unorm16x2 },
   { "unorm16x4", (uint32_t)WGPUVertexFormat_Unorm16x4 },
   { "snorm16", (uint32_t)WGPUVertexFormat_Snorm16 },
   { "snorm16x2", (uint32_t)WGPUVertexFormat_Snorm16x2 },
   { "snorm16x4", (uint32_t)WGPUVertexFormat_Snorm16x4 },
   { "float16", (uint32_t)WGPUVertexFormat_Float16 },
   { "float16x2", (uint32_t)WGPUVertexFormat_Float16x2 },
   { "float16x4", (uint32_t)WGPUVertexFormat_Float16x4 },
   { "float32", (uint32_t)WGPUVertexFormat_Float32 },
   { "float32x2", (uint32_t)WGPUVertexFormat_Float32x2 },
   { "float32x3", (uint32_t)WGPUVertexFormat_Float32x3 },
   { "float32x4", (uint32_t)WGPUVertexFormat_Float32x4 },
   { "uint32", (uint32_t)WGPUVertexFormat_Uint32 },
   { "uint32x2", (uint32_t)WGPUVertexFormat_Uint32x2 },
   { "uint32x3", (uint32_t)WGPUVertexFormat_Uint32x3 },
   { "uint32x4", (uint32_t)WGPUVertexFormat_Uint32x4 },
   { "sint32", (uint32_t)WGPUVertexFormat_Sint32 },
   { "sint32x2", (uint32_t)WGPUVertexFormat_Sint32x2 },
   { "sint32x3", (uint32_t)WGPUVertexFormat_Sint32x3 },
   { "sint32x4", (uint32_t)WGPUVertexFormat_Sint32x4 },
   { "unorm10-10-10-2", (uint32_t)WGPUVertexFormat_Unorm10_10_10_2 },
   { "unorm8x4-bgra", (uint32_t)WGPUVertexFormat_Unorm8x4BGRA },
   { nullptr, 0 }
};

static const EnumEntry kVertexStepMode[] = {
   { "vertex", (uint32_t)WGPUVertexStepMode_Vertex },
   { "instance", (uint32_t)WGPUVertexStepMode_Instance },
   { nullptr, 0 }
};

static const EnumEntry kErrorFilter[] = {
   { "validation", (uint32_t)WGPUErrorFilter_Validation },
   { "out-of-memory", (uint32_t)WGPUErrorFilter_OutOfMemory },
   { "internal", (uint32_t)WGPUErrorFilter_Internal },
   { nullptr, 0 }
};
