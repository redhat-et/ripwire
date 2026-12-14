// exportmacrofix/neg/legit.cpp — legitimate C++ that only LOOKS like an export-macro class head. Nothing here may move:
// with RIPWIRE_BASE_BIN the gate requires the map, --metrics and --uses answers to be byte-identical to the base binary's.
#define LIB_API __attribute__( ( visibility( "default" ) ) )
// class LIB_API InComment { int commented; };
#include <sys/stat.h>

class LIB_API Forward;           // a forward declaration with a macro: left as the grammar reads it
struct LIB_API ForwardStruct;
class Plain;

class Base
{
public:
    virtual ~Base() = default;
    virtual int baseRun();
};

class Derived : public Base
{
public:
    int baseRun() override;
};

template <class T>
class Holder final
{
public:
    T held;
    T get() const;
};

template <>
class Holder<int>
{
public:
    int specialized();
};

class Outer
{
public:
    class Inner;
    friend class Base;
    struct Flags
    {
        unsigned FLAG_A : 1;
        unsigned FLAG_B : 3;
    };
};

struct POINT
{
    int x;
    int y;
};

enum class Mode
{
    A,
    B
};

struct POINT makePoint( int x, int y )
{
    struct POINT p { x, y };           // brace-initialised variable of an ALL-CAPS elaborated type
    struct POINT q {};                 // value-initialised: an empty body is never read as a class
    struct stat st;                    // `struct stat st;` — an elaborated-type variable
    struct POINT* raw = nullptr;
    const char*   text = "class LIB_API InString { int s; };";
    (void)st;
    (void)raw;
    (void)text;
    (void)q;
    return p;
}

int useAll()
{
    Derived d;
    return d.baseRun() + makePoint( 1, 2 ).x;
}
