// SPDX-License-Identifier: MIT
// The pages of options, see options.h.

#include "window/options.h"

#include "library/tools.h"
#include "profile/text.h"
#include "window/preview.h"

#include <QGridLayout>
#include <QIntValidator>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int CONTROL_WIDTH = 200;
constexpr int NARROW = 760;

/** Takes an empty field too, which means no limit. Qt would otherwise wait
 * for a number and never report that the field was left. */
class LimitValidator : public QIntValidator {
public:
    using QIntValidator::QIntValidator;

    State validate(QString &text, int &at) const override {
        return text.isEmpty() ? Acceptable : QIntValidator::validate(text, at);
    }
};

QString typed(const std::vector<std::string> &variables) {
    QStringList words;
    for (const std::string &variable : variables)
        words << QString::fromStdString(shellQuoted(variable));
    return words.join(' ');
}

QVBoxLayout *column(QBoxLayout *columns, int stretch = 1) {
    auto *made = new QVBoxLayout;
    made->setSpacing(0);
    columns->addLayout(made, stretch);
    return made;
}

} // namespace

OptionPage::OptionPage(QWidget *parent)
    : QWidget(parent), columns(new QBoxLayout(QBoxLayout::LeftToRight, this)) {
    setObjectName("scrolled");
    columns->setContentsMargins(32, 12, 32, 24);
    columns->setSpacing(64);
}

void OptionPage::show(const Subject &subject) {
    for (const auto &load : loads)
        load(subject);
}

void OptionPage::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    const bool narrow = width() < NARROW;
    columns->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    columns->setSpacing(narrow ? 12 : width() < 1000 ? 36 : 64);
}

Row *OptionPage::addRow(QVBoxLayout *column, const QString &name, QWidget *control,
                        const Field *field, const QString &warning) {
    auto *row = new Row(name, control, warning);
    column->addWidget(row);
    if (field) {
        onShow([row, field](const Subject &subject) {
            row->undo->setVisible(subject.global && !field->same(subject.profile, *subject.global));
        });
        connect(row->undo, &QToolButton::clicked, this, [this, field] { emit reset(field); });
    }
    return row;
}

Row *OptionPage::addSwitch(QVBoxLayout *column, const QString &name, bool Profile::*option,
                           const Field *field, const QString &warning) {
    auto *control = new Switch(name);
    connect(control, &Switch::clicked, this, [this, option](bool on) {
        emit changed([option, on](Profile &profile) { profile.*option = on; });
    });
    onShow([control, option](const Subject &subject) {
        control->setChecked(subject.profile.*option);
    });
    return addRow(column, name, control, field, warning);
}

LaunchOptions::LaunchOptions(QWidget *parent) : OptionPage(parent) {
    QVBoxLayout *left = column(columns);
    QVBoxLayout *right = column(columns);
    for (const auto &[side, name] : {QPair(left, tr("Performance")), QPair(right, tr("Launch"))}) {
        side->addSpacing(8);
        side->addWidget(styledLabel(name, "heading"));
    }

    auto *limit = new QLineEdit;
    limit->setPlaceholderText(tr("Off"));
    limit->setValidator(new LimitValidator(0, 9999, limit));
    limit->setFixedWidth(CONTROL_WIDTH);
    limit->setAccessibleName(tr("FPS limit"));
    connect(limit, &QLineEdit::editingFinished, this, [this, limit] {
        // leaving the field untouched is not a change
        if (!limit->isModified())
            return;
        limit->setModified(false);
        const int fps = limit->text().toInt();
        emit changed([fps](Profile &profile) { profile.fpsLimit = fps; });
    });
    onShow([limit](const Subject &subject) {
        if (limit->hasFocus() && limit->isModified())
            return;
        const int fps = subject.profile.fpsLimit;
        limit->setText(fps > 0 ? QString::number(fps) : QString());
    });
    addRow(left, tr("FPS limit"), limit, &FIELD<&Profile::fpsLimit>);

    auto *method = new Segments(tr("Limit method"), {tr("Early"), tr("Late")});
    method->setFixedWidth(CONTROL_WIDTH);
    connect(method, &Segments::picked, this, [this](int index) {
        emit changed([index](Profile &profile) { profile.limitMethod = LimitMethod(index); });
    });
    onShow([method](const Subject &subject) { method->pick(int(subject.profile.limitMethod)); });
    addRow(left, tr("Limit method"), method, &FIELD<&Profile::limitMethod>);

    auto *vsync = new Choice(tr("VSync"));
    vsync->addItems({tr("Default"), tr("Off"), tr("On"), tr("Adaptive"), tr("Mailbox")});
    vsync->setFixedWidth(CONTROL_WIDTH);
    connect(vsync, &QComboBox::activated, this, [this](int index) {
        emit changed([index](Profile &profile) { profile.vsync = VSync(index); });
    });
    onShow([vsync](const Subject &subject) { vsync->setCurrentIndex(int(subject.profile.vsync)); });
    addRow(left, tr("VSync"), vsync, &FIELD<&Profile::vsync>);

    auto *filtering = new Choice(tr("Texture filtering"));
    filtering->addItem(tr("Default"), 0);
    for (const int level : {2, 4, 8, 16})
        filtering->addItem(QString::number(level) + 'x', level);
    filtering->setFixedWidth(CONTROL_WIDTH);
    connect(filtering, &QComboBox::activated, this, [this, filtering] {
        const int level = filtering->currentData().toInt();
        emit changed([level](Profile &profile) { profile.anisotropy = level; });
    });
    onShow([filtering](const Subject &subject) {
        filtering->setCurrentIndex(qMax(0, filtering->findData(subject.profile.anisotropy)));
    });
    addRow(left, tr("Texture filtering"), filtering, &FIELD<&Profile::anisotropy>);

    Row *cores = addSwitch(left, tr("Fast cores only"), &Profile::fastCores, nullptr,
                           tr("Can make some games slower"));
    onShow([cores](const Subject &subject) {
        cores->setVisible(subject.global && subject.fastCores);
    });

    const auto text = [&](const QString &name, const QString &example, const Field *field,
                          auto read, auto write) {
        auto *line = new QLineEdit;
        line->setProperty("mono", true);
        line->setPlaceholderText(example);
        line->setMinimumWidth(CONTROL_WIDTH);
        line->setAccessibleName(name);
        connect(line, &QLineEdit::editingFinished, this, [this, line, write] {
            if (!line->isModified())
                return;
            line->setModified(false);
            const std::string content = line->text().toStdString();
            emit changed([write, content](Profile &profile) { write(profile, content); });
        });
        onShow([line, read](const Subject &subject) {
            if (!line->hasFocus() || !line->isModified())
                line->setText(read(subject.profile));
        });
        Row *row = addRow(left, name, line, field);
        // so the two fields start at the same place
        row->label->setMinimumWidth(96);
        static_cast<QBoxLayout *>(row->layout())->setStretchFactor(line, 3);
    };
    text(
        tr("Variables"), "NAME=value", &FIELD<&Profile::variables>,
        [](const Profile &profile) { return typed(profile.variables); },
        [](Profile &profile, const std::string &content) {
            profile.variables.clear();
            for (const std::string &word : shellWords(content)) {
                if (isVariable(word))
                    profile.variables.push_back(word);
            }
        });
    text(
        tr("Arguments"), "-dx11", &FIELD<&Profile::arguments>,
        [](const Profile &profile) { return QString::fromStdString(profile.arguments); },
        [](Profile &profile, const std::string &content) { profile.arguments = content; });
    left->addStretch();

    addSwitch(right, tr("Game performance"), &Profile::gamePerformance,
              &FIELD<&Profile::gamePerformance>);
    // only what the chosen Proton knows. HDR is rare enough to stay hidden
    // while the Proton is not known
    const auto proton = [&](const QString &name, bool Profile::*option, const Field *field,
                            const char *variable, bool usual) {
        Row *row = addSwitch(right, name, option, field);
        onShow([row, variable, usual](const Subject &subject) {
            row->setVisible(
                !subject.global ||
                (subject.proton.isEmpty() ? usual : protonReads(subject.proton, variable)));
        });
    };
    proton(tr("Wayland"), &Profile::wayland, &FIELD<&Profile::wayland>, "PROTON_ENABLE_WAYLAND",
           true);
    proton(tr("HDR"), &Profile::hdr, &FIELD<&Profile::hdr>, "PROTON_ENABLE_HDR", false);
    proton(tr("DLSS upgrade"), &Profile::dlssUpgrade, &FIELD<&Profile::dlssUpgrade>,
           "PROTON_DLSS_UPGRADE", true);
    proton(tr("Local shader cache"), &Profile::localShaderCache, &FIELD<&Profile::localShaderCache>,
           "PROTON_LOCAL_SHADER_CACHE", true);
    addSwitch(right, tr("Keep shader cache"), &Profile::keepShaderCache,
              &FIELD<&Profile::keepShaderCache>);
    addSwitch(right, tr("Discord bridge"), &Profile::discordBridge,
              &FIELD<&Profile::discordBridge>);
    right->addStretch();
}

HudOptions::HudOptions(QWidget *parent) : OptionPage(parent) {
    QVBoxLayout *left = column(columns, 4);
    QVBoxLayout *right = column(columns, 5);

    addSwitch(left, tr("Show"), &Profile::overlay, &FIELD<&Profile::overlay>);

    static constexpr HudItems FPS_ONLY{true,  false, false, false, false,
                                       false, false, false, false, false};
    static constexpr HudItems BASIC{true,  true,  false, true,  false,
                                    false, false, true,  false, false};
    static constexpr std::array LAYOUTS{FPS_ONLY, BASIC, HudItems{}};
    auto *layout = new Segments(tr("Layout"), {tr("FPS"), tr("Basic"), tr("Full")});
    layout->setFixedWidth(CONTROL_WIDTH);
    connect(layout, &Segments::picked, this, [this](int index) {
        emit changed([index](Profile &profile) { profile.hud = LAYOUTS[size_t(index)]; });
    });
    onShow([layout](const Subject &subject) {
        const auto found = std::ranges::find(LAYOUTS, subject.profile.hud);
        layout->pick(found == LAYOUTS.end() ? -1 : int(found - LAYOUTS.begin()));
    });
    addRow(left, tr("Layout"), layout, &FIELD<&Profile::hud>);

    auto *items = new QFrame;
    items->setProperty("row", true);
    auto *grid = new QGridLayout(items);
    grid->setContentsMargins(0, 8, 0, 8);
    grid->setVerticalSpacing(0);
    const QList<QPair<QString, bool HudItems::*>> names{
        {tr("FPS"), &HudItems::fps},
        {tr("1% low"), &HudItems::onePercentLow},
        {tr("Frame time"), &HudItems::frameTime},
        {tr("GPU load"), &HudItems::gpuLoad},
        {tr("GPU temp"), &HudItems::gpuTemperature},
        {tr("GPU power"), &HudItems::gpuPower},
        {tr("VRAM"), &HudItems::vram},
        {tr("CPU load"), &HudItems::cpuLoad},
        {tr("CPU temp"), &HudItems::cpuTemperature},
        {tr("RAM"), &HudItems::ram},
    };
    for (int i = 0; i < names.size(); ++i) {
        const auto &[name, item] = names[i];
        auto *tick = new Tick(name);
        connect(tick, &Tick::clicked, this, [this, item = item](bool on) {
            emit changed([item, on](Profile &profile) { profile.hud.*item = on; });
        });
        onShow([tick, item = item](const Subject &subject) {
            tick->setChecked(subject.profile.hud.*item);
        });
        grid->addWidget(tick, i / 3, i % 3, Qt::AlignLeft);
        grid->setColumnStretch(i % 3, 1);
    }
    left->addWidget(items);

    auto *position = new Choice(tr("Position"));
    position->addItems({tr("Top left"), tr("Top right"), tr("Bottom left"), tr("Bottom right")});
    position->setFixedWidth(CONTROL_WIDTH);
    connect(position, &QComboBox::activated, this, [this](int index) {
        emit changed([index](Profile &profile) { profile.hudPosition = HudPosition(index); });
    });
    onShow([position](const Subject &subject) {
        position->setCurrentIndex(int(subject.profile.hudPosition));
    });
    addRow(left, tr("Position"), position, &FIELD<&Profile::hudPosition>);

    const auto slider = [&](const QString &name, int least, int most, int step,
                            int Profile::*option, const Field *field) {
        auto *control = new QSlider(Qt::Horizontal);
        control->setRange(least, most);
        control->setSingleStep(step);
        control->setPageStep(step);
        control->setFixedWidth(CONTROL_WIDTH);
        control->setAccessibleName(name);
        connect(control, &QSlider::valueChanged, this, [this, option](int value) {
            emit changed([option, value](Profile &profile) { profile.*option = value; });
        });
        onShow([control, option](const Subject &subject) {
            const QSignalBlocker quiet(control);
            control->setValue(subject.profile.*option);
        });
        addRow(left, name, control, field);
    };
    slider(tr("Text size"), 14, 40, 1, &Profile::hudTextSize, &FIELD<&Profile::hudTextSize>);
    slider(tr("Background"), 0, 100, 5, &Profile::hudBackground, &FIELD<&Profile::hudBackground>);
    left->addStretch();

    right->addSpacing(14);
    auto *preview = new HudPreview;
    onShow([preview](const Subject &subject) { preview->show(subject.profile); });
    right->addWidget(preview);
    right->addStretch();
}
