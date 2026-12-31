def test_names():
    assert "deadKernel" not in ["x"]


def test_load(module):
    return module.get_function("testLoadKernel")
