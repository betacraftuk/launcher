#include "DiscordRpcWidget.hpp"

#include <QEvent>
#include <QPainter>

#include "../../game/DiscordPresence.hpp"
#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../../theme/LauncherStyle.hpp"
#include "../../theme/icons/Icons.hpp"
#include "account/AccountList.hpp"
#include "instance/InstanceList.hpp"
#include "ui_DiscordRpcWidget.h"

DiscordRpcWidget::DiscordRpcWidget(QWidget *parent) : QWidget(parent), _ui(new Ui::DiscordRpcWidget), _targetEdit(nullptr) {
    UiTranslator::setup(_ui, this, "settings.discord.");

    _targetEdit = _ui->generalDetailsEdit;
    _icon = QPixmap(":/assets/icon-macos-dark.png").scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    _ui->previewFrame->setBackgroundRole(QPalette::Button);

    auto titleFont = _ui->previewTitle->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    _ui->previewTitle->setFont(titleFont);

    const QList<QLabel *> lines = {_ui->previewDetails, _ui->previewState, _ui->previewElapsed};
    for (const auto line : lines) {
        auto font = line->font();
        font.setPointSizeF(font.pointSizeF() * 0.85);
        line->setFont(font);
    }

    _ui->previewDetails->installEventFilter(this);

    updatePreviewAppearance();

    const QList<QLineEdit *> edits = {_ui->generalDetailsEdit, _ui->generalStateEdit, _ui->serverDetailsEdit, _ui->serverStateEdit};
    for (const auto edit : edits) {
        edit->installEventFilter(this);
        connect(edit, SIGNAL(textEdited(QString)), this, SLOT(onEdited()));
    }

    const QList<QAbstractButton *> checkboxes = {_ui->enabledCheckbox, _ui->generalPlaytimeCheckbox, _ui->generalAccountCheckbox,
        _ui->serverPlaytimeCheckbox, _ui->serverAccountCheckbox, _ui->serverAddressCheckbox};
    for (const auto checkbox : checkboxes) {
        connect(checkbox, SIGNAL(clicked()), this, SLOT(onEdited()));
    }

    const QList<QAbstractButton *> placeholders = {_ui->generalInstancePlaceholder, _ui->generalVersionPlaceholder,
        _ui->generalPlaytimePlaceholder, _ui->generalAccountPlaceholder, _ui->serverInstancePlaceholder,
        _ui->serverVersionPlaceholder, _ui->serverServerPlaceholder, _ui->serverPlaytimePlaceholder, _ui->serverAccountPlaceholder};
    for (const auto placeholder : placeholders) {
        connect(placeholder, SIGNAL(clicked()), this, SLOT(onPlaceholderClicked()));
    }

    connect(_ui->modeTabs, SIGNAL(currentChanged(int)), this, SLOT(onModeChanged(int)));

    _base = core::Settings::get()->discordRpc;
    _base.details.clear();
    _base.state.clear();
    _base.serverDetails.clear();
    _base.serverState.clear();
    setValues(core::Settings::get()->discordRpc);
}

DiscordRpcWidget::~DiscordRpcWidget() {
    delete _ui;
}

void DiscordRpcWidget::setValues(const core::Settings::DiscordRpc &values) {
    _ui->enabledCheckbox->setChecked(values.enabled);
    _ui->generalDetailsEdit->setText(QString::fromStdString(values.details));
    _ui->generalStateEdit->setText(QString::fromStdString(values.state));
    _ui->generalPlaytimeCheckbox->setChecked(values.showPlaytime);
    _ui->generalAccountCheckbox->setChecked(values.showAccount);
    _ui->serverDetailsEdit->setText(QString::fromStdString(values.serverDetails));
    _ui->serverStateEdit->setText(QString::fromStdString(values.serverState));
    _ui->serverPlaytimeCheckbox->setChecked(values.serverShowPlaytime);
    _ui->serverAccountCheckbox->setChecked(values.serverShowAccount);
    _ui->serverAddressCheckbox->setChecked(values.showAddress);
    _ui->body->setEnabled(values.enabled);

    updatePlaceholders();
    updatePreview();
}

void DiscordRpcWidget::setBase(const core::Settings::DiscordRpc &base) {
    _base = base;

    updatePlaceholders();
    updatePreview();
}

void DiscordRpcWidget::setPreviewInstance(const std::shared_ptr<core::Instance> &instance) {
    _previewInstance = instance;
    updatePreview();
}

core::Settings::DiscordRpc DiscordRpcWidget::values() const {
    core::Settings::DiscordRpc values;
    values.enabled = _ui->enabledCheckbox->isChecked();
    values.details = text(_ui->generalDetailsEdit);
    values.state = text(_ui->generalStateEdit);
    values.showPlaytime = _ui->generalPlaytimeCheckbox->isChecked();
    values.showAccount = _ui->generalAccountCheckbox->isChecked();
    values.serverDetails = text(_ui->serverDetailsEdit);
    values.serverState = text(_ui->serverStateEdit);
    values.serverShowPlaytime = _ui->serverPlaytimeCheckbox->isChecked();
    values.serverShowAccount = _ui->serverAccountCheckbox->isChecked();
    values.showAddress = _ui->serverAddressCheckbox->isChecked();
    return values;
}

void DiscordRpcWidget::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);

    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updatePreviewAppearance();
        updatePreview();
    }
}

void DiscordRpcWidget::updatePreviewAppearance() {
    QPalette framePalette;
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        framePalette.setBrush(group, QPalette::Base, palette().brush(group, QPalette::Button));
    }
    _ui->previewFrame->setPalette(framePalette);
    _ui->previewFrame->setAutoFillBackground(!LauncherStyle::isWindows11Active());

    QPalette mutedPalette;
    mutedPalette.setColor(QPalette::WindowText, palette().color(QPalette::PlaceholderText));
    _ui->previewElapsed->setPalette(mutedPalette);
}

bool DiscordRpcWidget::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::Resize && watched == _ui->previewDetails) {
        elidePreview();
    }

    if (event->type() == QEvent::FocusIn) {
        if (const auto edit = qobject_cast<QLineEdit *>(watched)) {
            _targetEdit = edit;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void DiscordRpcWidget::onModeChanged(const int index) {
    if (!_ui->modeTabs->widget(index)->isAncestorOf(_targetEdit)) {
        _targetEdit = isServerMode() ? _ui->serverDetailsEdit : _ui->generalDetailsEdit;
    }

    updatePreview();
}

void DiscordRpcWidget::onEdited() {
    _ui->body->setEnabled(_ui->enabledCheckbox->isChecked());

    updatePlaceholders();
    updatePreview();
    emit signal_changed();
}

void DiscordRpcWidget::onPlaceholderClicked() {
    const auto button = qobject_cast<QAbstractButton *>(sender());
    if (button == nullptr) {
        return;
    }

    _targetEdit->insert(button->text());
    _targetEdit->setFocus();
    onEdited();
}

bool DiscordRpcWidget::isServerMode() const {
    return _ui->modeTabs->currentWidget() == _ui->serverPage;
}

void DiscordRpcWidget::updatePlaceholders() {
    const auto rpc = effective();
    _ui->generalDetailsEdit->setPlaceholderText(orDefault(_base.details, "default_details"));
    _ui->generalStateEdit->setPlaceholderText(orDefault(_base.state, "default_state"));
    _ui->serverDetailsEdit->setPlaceholderText(_base.serverDetails.empty()
        ? orDefault(rpc.details, "default_details")
        : QString::fromStdString(_base.serverDetails));
    _ui->serverStateEdit->setPlaceholderText(orDefault(_base.serverState, "default_server_state"));
}

void DiscordRpcWidget::updatePreview() {
    auto instance = _previewInstance != nullptr ? _previewInstance : core::InstanceList::getSelected();
    if (instance == nullptr) {
        instance = std::make_shared<core::Instance>("Beta 1.7.3", "", "b1.7.3");
    }

    const auto server = isServerMode();
    const auto account = core::AccountList::getOrSelected(instance->getAccountId());
    const auto accountName = account == nullptr ? std::string("Steve") : account->getUsername();
    const auto address = server
        ? (instance->getServerIp().empty() ? std::string("example.com") : instance->getServerIp())
        : std::string();

    const auto rpc = effective();
    const auto lines = DiscordPresence::describe(rpc, instance, accountName, address);
    const auto showAccount = server ? rpc.serverShowAccount : rpc.showAccount;
    const auto elapsed = DiscordPresence::formatElapsed(instance->getTotalPlayTime());
    _ui->previewDetails->setProperty(FULL_TEXT, lines.details);
    _ui->previewState->setProperty(FULL_TEXT, lines.state);
    _ui->previewElapsed->setProperty(FULL_TEXT, i18n::translate("settings.discord.preview_elapsed").arg(elapsed));
    _ui->previewElapsed->setVisible(server ? rpc.serverShowPlaytime : rpc.showPlaytime);
    elidePreview();

    const auto ratio = devicePixelRatioF();
    QPixmap image(QSize(48, 48) * ratio);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(QRect(0, 0, 48, 48), _icon);

        if (showAccount && account != nullptr) {
            const auto head = Icons::getUserHead(account->getUuid()).pixmap(16, 16);
            if (!head.isNull()) {
                painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
                painter.fillRect(QRect(30, 30, 18, 18), palette().color(QPalette::Button));
                painter.drawPixmap(QRect(31, 31, 16, 16), head);
            }
        }
    }
    _ui->previewImage->setPixmap(image);
}

void DiscordRpcWidget::elidePreview() const {
    const QList<QLabel *> labels = {_ui->previewDetails, _ui->previewState, _ui->previewElapsed};
    for (const auto label : labels) {
        const auto text = label->property(FULL_TEXT).toString();
        label->setText(label->fontMetrics().elidedText(text, Qt::ElideRight, label->width()));
    }
}

core::Settings::DiscordRpc DiscordRpcWidget::effective() const {
    auto rpc = values();
    if (rpc.details.empty()) {
        rpc.details = _base.details;
    }
    if (rpc.state.empty()) {
        rpc.state = _base.state;
    }
    if (rpc.serverDetails.empty()) {
        rpc.serverDetails = _base.serverDetails;
    }
    if (rpc.serverState.empty()) {
        rpc.serverState = _base.serverState;
    }

    return rpc;
}

QString DiscordRpcWidget::orDefault(const std::string &value, const std::string &key) {
    return value.empty()
        ? i18n::translate("settings.discord." + key)
        : QString::fromStdString(value);
}

std::string DiscordRpcWidget::text(const QLineEdit *edit) {
    return edit->text().trimmed().toStdString();
}
