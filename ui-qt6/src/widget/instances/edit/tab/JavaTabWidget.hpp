#pragma once

#include "../../BaseInstanceWidget.hpp"
#include "JavaTabSetCustomWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class JavaTabWidget;
}

class JavaTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit JavaTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~JavaTabWidget() override;
    void setJavaInfo(bool exists, const std::string &vendor, const std::string &version, const std::string &arch, const std::string &path);
    void writeTo(core::Instance &target) const;
    void applyChanges();
signals:
    void signal_invalidData();
    void signal_correctData();
    void signal_javaChanged();
public slots:
    void onDefaultToggled(bool checked);
    void onSetCustomClicked();
    void onCustomSelectionClosed();
    void onCustomJavaSet(const QString &);
    void onGameVersionChanged(const QString &);
    void onLoaderChanged(const QString &);
    void onMemoryValueChanged();
    void onMemoryResetClicked();

protected:
    std::shared_ptr<core::Instance> _instance;

    Ui::JavaTabWidget *_ui;

    std::string _instanceName;
    std::string _instanceJavaInstallPath;
    std::string _instanceGameVersion;
    std::string _instanceLoaderUid;

    JavaTabSetCustomWidget *_setCustomWidget = nullptr;
};
