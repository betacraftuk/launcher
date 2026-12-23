#pragma once

#include <QTimer>

#include "instance/Instance.hpp"
#include "instance/InstanceList.hpp"

class GameTimeTracker : public QObject {
    Q_OBJECT
public:
    explicit GameTimeTracker(const std::shared_ptr<core::Instance> &instance) :
        _ticks(0), _time(0), _instancePath(instance->getPath()), _timer(new QTimer(this)) {
        connect(this->_timer, SIGNAL(timeout()), this, SLOT(tick()));
    }

public slots:
    void start() const;
    void tick();
    void finish();

private:
    void save();
    uint_fast8_t _ticks;
    uint_fast8_t _time;
    std::string _instancePath;
    QTimer *_timer;
};
