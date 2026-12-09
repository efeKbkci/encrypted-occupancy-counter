#include "app_config.h"

void runTransmitter();
void runReceiver();

int main() {
#ifdef ROLE_TRANSMITTER
    runTransmitter();
#else
    runReceiver();
#endif
    return 0;
}
