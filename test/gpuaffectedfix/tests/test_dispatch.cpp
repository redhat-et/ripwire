struct Lib;
void* pick_blur( Lib& lib );

int test_pick_blur( Lib& lib )
{
    return pick_blur( lib ) != nullptr;
}
