#ifndef OCCUPANCY_LOGIC_H
#define OCCUPANCY_LOGIC_H

class OccupancyLogic {
    private:
        int currentCount;
        const int MAX_CAPACITY;

    public:
        // capacity: the count at which the building is "FULL"
        explicit OccupancyLogic(int capacity = 9999);
        void personEntered();
        void personExited();
        int getCount() const;
        bool isFull() const;
        bool isEmpty() const;
};

#endif
