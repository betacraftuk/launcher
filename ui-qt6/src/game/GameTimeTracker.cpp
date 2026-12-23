#include "GameTimeTracker.hpp"

#include "instance/InstanceList.hpp"

void GameTimeTracker::start() const {
    const auto instance = core::InstanceList::get(this->_instancePath);
    instance->resetLastPlayTime();
    instance->update();

    this->_timer->start(1000);
}

void GameTimeTracker::tick() {
    this->_ticks++;

    this->_time++;

    this->save();
}

void GameTimeTracker::finish() {
    this->_timer->stop();
    this->_ticks = 60;
    this->save();
}

void GameTimeTracker::save() {
    if (this->_ticks >= 60) {
        this->_ticks = 0;

        const auto instance = core::InstanceList::get(this->_instancePath);
        instance->addLastPlayTime(this->_time);
        instance->addTotalPlayTime(this->_time);
        instance->update();

        this->_time = 0;
    }
}
