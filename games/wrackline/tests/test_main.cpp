// Apart from the tests: on Windows doctest brings windows.h in here, whose macros (near, far) break the game's headers.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
