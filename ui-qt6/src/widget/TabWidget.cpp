#include "TabWidget.hpp"

void TabWidget::setActivated() {
    _activated = true;
}

void TabWidget::setDeactivated() {
    _activated = false;
}

bool TabWidget::activated() const {
    return _activated;
}
