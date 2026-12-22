// mlx style: a templated [[kernel]] in a header, instantiated and looked up by a string elsewhere.
template <typename T>
[[kernel]] void soft_rows( device T* x [[buffer(0)]], uint i [[thread_position_in_grid]] )
{
    x[i] = x[i];
}
