import Metal

func buildTint(library: MTLLibrary, values: MTLFunctionConstantValues) throws -> MTLFunction {
    return try library.makeFunction(name: "tintKernel", constantValues: values)
}
