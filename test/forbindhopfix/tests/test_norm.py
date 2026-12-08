import torch


def test_fused_rms_norm():
    x = torch.ones(4, 8)
    out = torch.empty_like(x)
    torch.ops._C.fused_rms_norm(out, x, 1e-6)
    assert out.shape == x.shape
