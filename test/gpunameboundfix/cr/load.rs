fn bind_turbo(module: &Module) {
    let f = module.load_function::<KernelFn>("turboKernel");
    f.launch();
}
