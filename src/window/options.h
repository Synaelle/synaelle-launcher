// SPDX-License-Identifier: MIT
// The two pages of options, for a game or for the global profile.

#pragma once

#include "profile/fields.h"
#include "window/controls.h"

#include <QWidget>

#include <functional>

class QBoxLayout;
class QVBoxLayout;

/** What the options are shown for. */
struct Subject {
    Profile profile;
    /** Null for the global profile itself, which has nothing to compare with. */
    const Profile *global = nullptr;
    /** The folder of the game's Proton, empty when it is not known. */
    QString proton;
    /** Whether this processor has fast cores to keep to. */
    bool fastCores = false;
};

/** Rows of settings that load a profile and report each change. */
class OptionPage : public QWidget {
    Q_OBJECT

public:
    using Change = std::function<void(Profile &)>;

    void show(const Subject &subject);

signals:
    void changed(const OptionPage::Change &change);
    /** Asks for one option as it is in the global profile. */
    void reset(const Field *field);

protected:
    explicit OptionPage(QWidget *parent = nullptr);

    Row *addRow(QVBoxLayout *column, const QString &name, QWidget *control, const Field *field,
                const QString &warning = {});
    Row *addSwitch(QVBoxLayout *column, const QString &name, bool Profile::*option,
                   const Field *field, const QString &warning = {});
    /** Called with each profile shown, to set the controls. */
    void onShow(std::function<void(const Subject &)> load) { loads << std::move(load); }
    void resizeEvent(QResizeEvent *event) override;

    /** The two columns, one under the other when the page is narrow. */
    QBoxLayout *columns;

private:
    QList<std::function<void(const Subject &)>> loads;
};

class LaunchOptions : public OptionPage {
    Q_OBJECT

public:
    explicit LaunchOptions(QWidget *parent = nullptr);
};

class HudOptions : public OptionPage {
    Q_OBJECT

public:
    explicit HudOptions(QWidget *parent = nullptr);
};
