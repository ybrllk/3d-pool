// Black Eight: Chinese 8-ball, 9-ball and snooker (see app/branding.hpp for the name).
#include "app/game_app.hpp"

#ifdef _WIN32
// Laptops with switchable graphics (NVIDIA Optimus / AMD PowerXpress) run unknown programs on
// the integrated GPU unless the executable exports these: ask for the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv) { return snooker::app::runApp(argc, argv); }
