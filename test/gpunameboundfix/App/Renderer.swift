import Metal

final class Renderer {
    let device: MTLDevice

    init(device: MTLDevice) {
        self.device = device
    }

    func buildPipelines() throws {
        guard let library = device.makeDefaultLibrary() else { return }
        let desc = MTLRenderPipelineDescriptor()
        desc.vertexFunction = library.makeFunction(name: "sceneVertex")
        let blurFn = library.makeFunction(name: "blurKernel")
        let next = library.makeFunction(name: "blurKernelV2")
        print("use blurKernel here")
        // load "unusedKernel" once the compute pass exists
        print("helperTone")
        _ = (blurFn, next, desc)
    }
}
