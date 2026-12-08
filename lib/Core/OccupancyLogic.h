#ifndef OCCUPANCY_LOGIC_H
#define OCCUPANCY_LOGIC_H

class OccupancyLogic {
    private:
        int currentCount;
        const int MAX_CAPACITY = 9999;

    public:
        OccupancyLogic();
        void personEntered();
        void personExited();
        int getCount() const;
        bool isFull() const;
        bool isEmpty() const;
};

#endif