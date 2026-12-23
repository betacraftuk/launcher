#include "EditInstanceWidget.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QGroupBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTextEdit>

#include "../../../MainWindow.hpp"
#include "../../../game/GameRunner.hpp"
#include "../../../i18n/i18n.hpp"
#include "../../../theme/icons/Icons.hpp"
#include "component/ComponentList.hpp"

EditInstanceWidget::EditInstanceWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit", parent), _instance(instance), _menu{new QTabWidget(this)},
    _appearanceTab{new AppearanceTabWidget(this, instance)},
    _gameTab{new GameTabWidget(this, instance)}, _javaTab{new JavaTabWidget(this, instance)},
    _legacyFixTab{new LegacyFixTabWidget(this, instance)},
    _miscTab{new MiscTabWidget(this, instance)}, _discordTab{new DiscordTabWidget(this, instance)}, _logsTab{new LogsTabWidget(this, instance)}, _playButton{new QPushButton(this)},
    _saveButton{new QPushButton(this)}, _changeCheckTimer{new QTimer(this)}, _cancelButton{new QPushButton(this)},
    _actionsLayout{new QGridLayout()}, _actionsWidget{new QWidget(this)} {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(translate("title").arg(QString::fromStdString(instance->getName())));

    _saveButton->setText(translate("actions.save"));
    _cancelButton->setText(translate("actions.cancel"));
    _actionsLayout->setContentsMargins(8, 8, 8, 8);
    _actionsLayout->addWidget(_playButton, 0, 0, Qt::AlignLeft);
    _actionsLayout->addWidget(_cancelButton, 0, 1);
    _actionsLayout->addWidget(_saveButton, 0, 2);
    _actionsLayout->setColumnStretch(0, 1);
    _actionsWidget->setLayout(_actionsLayout);

    int tabIndex = 0;
    _menu->addTab(_gameTab, translate("tab.game.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("gamepad"));
    tabIndex++;

    _menu->addTab(_appearanceTab, translate("tab.appearance.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("image"));
    tabIndex++;

    _menu->addTab(_legacyFixTab, translate("tab.legacyfix.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("wrench"));
    _menu->setTabVisible(tabIndex, core::ComponentList::isApplicable("legacyfix", instance));
    tabIndex++;

    _menu->addTab(_javaTab, translate("tab.java.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("mug-hot"));
    tabIndex++;

    _menu->addTab(_miscTab, translate("tab.options.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("gavel"));
    tabIndex++;

    _menu->addTab(_discordTab, translate("tab.discord.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("discord"));
    tabIndex++;

    _menu->addTab(_logsTab, translate("tab.logs.title"));
    _menu->setTabIcon(tabIndex, Icons::getIcon("file-lines"));
    if (GameRunner::isInstanceRunning(instance->getPath())) {
        _menu->setCurrentIndex(tabIndex);
    }

    _layout->addWidget(_menu, 0, 0, 1, 11);
    _layout->addWidget(_actionsWidget, 1, 0, 1, 11);

    _layout->setSpacing(0);
    _layout->setContentsMargins(0, 0, 0, 0);

    resize(760, 600);
    setMinimumSize(600, 600);

    _changeCheckTimer->setSingleShot(true);
    _changeCheckTimer->setInterval(0);
    _savedSnapshot = snapshot();
    watchForChanges(_appearanceTab);
    watchForChanges(_gameTab);
    watchForChanges(_javaTab);
    watchForChanges(_miscTab);
    watchForChanges(_discordTab);
    updateButtons();

    connect(_changeCheckTimer, &QTimer::timeout, this, &EditInstanceWidget::updateButtons);
    connect(MainWindow::getBottomWidget(), &BottomWidget::signal_runStateChanged, this, &EditInstanceWidget::onRunStateChanged);
    connect(_playButton, &QPushButton::clicked, this, &EditInstanceWidget::onPlayButtonClicked);
    connect(_saveButton, SIGNAL(clicked(bool)), this, SLOT(onInstanceSaveButtonClicked()));
    connect(_cancelButton, &QPushButton::clicked, this, &QWidget::close);
    connect(_javaTab, SIGNAL(signal_correctData()), this, SLOT(onCorrectData()));
    connect(_javaTab, SIGNAL(signal_invalidData()), this, SLOT(onInvalidData()));
    connect(_javaTab, &JavaTabWidget::signal_javaChanged, _changeCheckTimer, qOverload<>(&QTimer::start));
    connect(_gameTab, &GameTabWidget::signal_componentToggled, _legacyFixTab, &LegacyFixTabWidget::setComponentEnabled);
    connect(_legacyFixTab, &LegacyFixTabWidget::signal_componentToggled, _gameTab, &GameTabWidget::setComponentEnabled);
    connect(_gameTab, SIGNAL(signal_minecraftVersionChanged(QString)), _javaTab, SLOT(onGameVersionChanged(QString)));
    connect(_gameTab, &GameTabWidget::signal_minecraftVersionChanged, this, &EditInstanceWidget::onMinecraftVersionChanged);
    connect(_gameTab, &GameTabWidget::signal_loaderChanged, _javaTab, &JavaTabWidget::onLoaderChanged);
}

void EditInstanceWidget::onMinecraftVersionChanged(const QString &version) {
    _menu->setTabVisible(_menu->indexOf(_legacyFixTab), core::ComponentList::isApplicable("legacyfix", _instance, version.toStdString()));
}

void EditInstanceWidget::onInvalidData() {
    _validData = false;
    updateButtons();
}

void EditInstanceWidget::onCorrectData() {
    _validData = true;
    updateButtons();
}

void EditInstanceWidget::watchForChanges(QWidget *tab) {
    const auto check = [this] { _changeCheckTimer->start(); };

    for (const auto lineEdit : tab->findChildren<QLineEdit *>()) {
        connect(lineEdit, &QLineEdit::textChanged, this, check);
    }
    for (const auto textEdit : tab->findChildren<QTextEdit *>()) {
        connect(textEdit, &QTextEdit::textChanged, this, check);
    }
    for (const auto textEdit : tab->findChildren<QPlainTextEdit *>()) {
        connect(textEdit, &QPlainTextEdit::textChanged, this, check);
    }
    for (const auto spinBox : tab->findChildren<QSpinBox *>()) {
        connect(spinBox, &QSpinBox::valueChanged, this, check);
    }
    for (const auto comboBox : tab->findChildren<QComboBox *>()) {
        connect(comboBox, &QComboBox::currentIndexChanged, this, check);
    }
    for (const auto groupBox : tab->findChildren<QGroupBox *>()) {
        connect(groupBox, &QGroupBox::toggled, this, check);
    }
    for (const auto button : tab->findChildren<QAbstractButton *>()) {
        connect(button, &QAbstractButton::toggled, this, check);
        connect(button, &QAbstractButton::clicked, this, check);
    }
    for (const auto view : tab->findChildren<QAbstractItemView *>()) {
        const auto model = view->model();
        if (model == nullptr) {
            continue;
        }

        connect(model, &QAbstractItemModel::dataChanged, this, check);
        connect(model, &QAbstractItemModel::rowsInserted, this, check);
        connect(model, &QAbstractItemModel::rowsRemoved, this, check);
        connect(model, &QAbstractItemModel::rowsMoved, this, check);
    }
}

nlohmann::json EditInstanceWidget::snapshot() const {
    auto instance = *_instance;
    _appearanceTab->writeTo(instance);
    _javaTab->writeTo(instance);
    _gameTab->writeTo(instance);
    _miscTab->writeTo(instance);
    _discordTab->writeTo(instance);
    return instance.toJson();
}

bool EditInstanceWidget::hasChanges() const {
    return _appearanceTab->hasPendingChanges() || _gameTab->hasPendingChanges() || snapshot() != _savedSnapshot;
}

void EditInstanceWidget::updateButtons() {
    _saveButton->setEnabled(_validData && hasChanges());

    const auto bottomWidget = MainWindow::getBottomWidget();
    switch (bottomWidget->getRunState(_instance->getPath())) {
        case BottomWidget::RunState::Idle:
            _playButton->setText(i18n::translate("bottom_bar.actions.play"));
            _playButton->setIcon(Icons::getIcon("play", QApplication::palette().text().color(), 0.75));
            _playButton->setEnabled(_validData && BottomWidget::getAccount(_instance) != nullptr);
            _playButton->setPalette(QGuiApplication::palette());
            break;
        case BottomWidget::RunState::Launching:
            _playButton->setText(i18n::translate("bottom_bar.status.launch_stages.launching"));
            _playButton->setIcon(Icons::getIcon("play", QApplication::palette().text().color(), 0.75));
            _playButton->setEnabled(false);
            _playButton->setPalette(QGuiApplication::palette());
            break;
        case BottomWidget::RunState::Running:
            _playButton->setText(i18n::translate("bottom_bar.actions.kill"));
            _playButton->setIcon(Icons::getIcon("xmark", BottomWidget::killColor(), 0.75));
            _playButton->setEnabled(true);
            _playButton->setPalette(BottomWidget::killPalette()); // todo: maybe not do this
            break;
    }
}

void EditInstanceWidget::onRunStateChanged(const std::string &instancePath) {
    if (instancePath == _instance->getPath()) {
        updateButtons();
    }
}

void EditInstanceWidget::save() {
    _appearanceTab->applyChanges();
    _javaTab->applyChanges();
    _gameTab->applyChanges();
    _miscTab->applyChanges();
    _discordTab->applyChanges();

    _instance->update();
    _savedSnapshot = snapshot();

    emit signal_instanceSettingsSaved();
}

void EditInstanceWidget::onInstanceSaveButtonClicked() {
    save();
    updateButtons();
}

void EditInstanceWidget::onPlayButtonClicked() {
    const auto bottomWidget = MainWindow::getBottomWidget();
    if (bottomWidget->getRunState(_instance->getPath()) == BottomWidget::RunState::Running) {
        bottomWidget->requestKill(this, _instance->getPath());
        return;
    }

    if (hasChanges()) {
        save();
    }

    bottomWidget->launch(_instance);
    updateButtons();
}
