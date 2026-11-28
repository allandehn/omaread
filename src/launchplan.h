#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

inline constexpr int kDefaultMaxWindows = 5;

struct LaunchPlan {
    bool refused = false;
    QString errorMessage;
    QString primaryTarget;
    QVector<QStringList> siblingArgLists;
};

inline LaunchPlan planMultiTargetLaunch(const QStringList &targets, int maxWindows,
                                          bool openAll, bool commonmark, bool noOpen)
{
    LaunchPlan plan;
    if (maxWindows < 1) {
        plan.refused = true;
        plan.errorMessage = QStringLiteral("omaread: --max-windows must be at least 1");
        return plan;
    }

    if (!openAll && targets.size() > maxWindows) {
        plan.refused = true;
        plan.errorMessage = QStringLiteral(
                                "omaread: refusing to open %1 targets (limit is %2). "
                                "Pass --all or --max-windows <n> to override.")
                                .arg(targets.size())
                                .arg(maxWindows);
        return plan;
    }

    if (targets.isEmpty())
        return plan;

    plan.primaryTarget = targets.constFirst();
    for (int i = 1; i < targets.size(); ++i) {
        QStringList args;
        if (commonmark)
            args << QStringLiteral("--commonmark");
        if (noOpen)
            args << QStringLiteral("--no-open");
        args << QStringLiteral("--") << targets.at(i);
        plan.siblingArgLists.append(args);
    }
    return plan;
}
