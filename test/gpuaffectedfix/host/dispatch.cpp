// The host half: binds the shader by a string, so no call edge reaches blur_main.
#include <string>

struct Lib
{
    void* get( const std::string& name );
};

void* pick_blur( Lib& lib )
{
    return lib.get( "blur_main" );
}

// DECOY: a caller-less ordinary function whose NAME starts with kernel — not a GPU entry point (no entry word in its head).
void kernel_unused()
{
}
