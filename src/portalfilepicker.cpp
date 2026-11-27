// PortalFilePicker follows Omacut (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QUrl>
#include <QUuid>
#include <QVariantMap>
#include <QWindow>

namespace {

struct PortalFilterRule {
    uint type = 0; // 0 = glob pattern, 1 = MIME type
    QString pattern;
};

struct PortalFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterRule &rule)
{
    arg.beginStructure();
    arg << rule.type << rule.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterRule &rule)
{
    arg.beginStructure();
    arg >> rule.type >> rule.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &filter)
{
    arg.beginStructure();
    arg << filter.name << filter.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &filter)
{
    arg.beginStructure();
    arg >> filter.name >> filter.rules;
    arg.endStructure();
    return arg;
}

void registerPortalMetaTypes()
{
    static const bool registered = [] {
        qDBusRegisterMetaType<PortalFilterRule>();
        qDBusRegisterMetaType<QList<PortalFilterRule>>();
        qDBusRegisterMetaType<PortalFilter>();
        qDBusRegisterMetaType<QList<PortalFilter>>();
        return true;
    }();
    Q_UNUSED(registered);
}

} // namespace

Q_DECLARE_METATYPE(PortalFilterRule)
Q_DECLARE_METATYPE(PortalFilter)

PortalFilePicker::PortalFilePicker(QObject *parent)
    : FilePicker(parent)
{
    registerPortalMetaTypes();
}

void PortalFilePicker::openMarkdownFile(QWindow *parentWindow, const QString &startDirectory)
{
    Q_UNUSED(parentWindow);

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(tr("Session D-Bus is unavailable; cannot open file picker."));
        return;
    }

    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"),
                       m_activeRequestPath,
                       QStringLiteral("org.freedesktop.portal.Request"),
                       QStringLiteral("Response"),
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    const QString token = QStringLiteral("omaread_") + QUuid::createUuid().toString(QUuid::Id128);
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("modal"), true);
    options.insert(QStringLiteral("multiple"), false);

    if (!startDirectory.isEmpty() && QFileInfo::exists(startDirectory))
        options.insert(QStringLiteral("current_folder"), QFile::encodeName(startDirectory) + '\0');

    QList<PortalFilter> filters;
    filters.append(PortalFilter{
        tr("Markdown files"),
        {PortalFilterRule{0, QStringLiteral("*.md")},
         PortalFilterRule{0, QStringLiteral("*.markdown")},
         PortalFilterRule{0, QStringLiteral("*.mkd")}}});
    filters.append(PortalFilter{
        tr("All files"),
        {PortalFilterRule{0, QStringLiteral("*")}}});
    options.insert(QStringLiteral("filters"), QVariant::fromValue(filters));

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.FileChooser"),
        QStringLiteral("OpenFile"));
    msg << QString() << tr("Open Markdown file") << options;

    QDBusPendingCall pending = bus.asyncCall(msg);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            emit failed(tr("Could not open system file picker: %1").arg(reply.error().message()));
            return;
        }
        m_activeRequestPath = reply.value().path();
        QDBusConnection::sessionBus().connect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            m_activeRequestPath,
            QStringLiteral("org.freedesktop.portal.Request"),
            QStringLiteral("Response"),
            this, SLOT(onPortalResponse(uint,QVariantMap)));
    });
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results)
{
    if (!m_activeRequestPath.isEmpty()) {
        QDBusConnection::sessionBus().disconnect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            m_activeRequestPath,
            QStringLiteral("org.freedesktop.portal.Request"),
            QStringLiteral("Response"),
            this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    if (response != 0) {
        emit cancelled();
        return;
    }

    const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
    if (uris.isEmpty()) {
        emit cancelled();
        return;
    }

    const QUrl url(uris.constFirst());
    if (url.isLocalFile())
        emit fileSelected(url.toLocalFile());
    else
        emit cancelled();
}
