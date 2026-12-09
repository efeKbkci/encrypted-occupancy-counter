#include "OccupancyLogic.h"

OccupancyLogic::OccupancyLogic(int capacity)
    : currentCount(0), MAX_CAPACITY(capacity) {}

void OccupancyLogic::personEntered() {
    if (currentCount < MAX_CAPACITY) {
        currentCount++;
    }
}

void OccupancyLogic::personExited() {
    if (currentCount > 0) {
        currentCount--;
    }
}

int OccupancyLogic::getCount() const {
    return currentCount;
}

bool OccupancyLogic::isFull() const {
    return currentCount >= MAX_CAPACITY;
}

bool OccupancyLogic::isEmpty() const {
    return currentCount == 0;
}