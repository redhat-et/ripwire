from .ops import my_add, my_norm


def forward(x):
    my_norm(x)
    my_add(x)
    return x
