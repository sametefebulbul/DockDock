#include "UserProfileService.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QStandardPaths>

namespace
{
constexpr int MaxNameLength = 40;
}

UserProfileService::UserProfileService(QObject *parent)
    : QObject(parent)
{
}

UserProfileService::~UserProfileService() = default;

QString UserProfileService::sanitizeName(const QString &raw)
{
    QString cleaned;
    cleaned.reserve(raw.size());
    for (const QChar ch : raw) {
        if (ch.category() == QChar::Other_Control
            || ch.unicode() < 0x20
            || ch.unicode() == 0x7f) {
            cleaned.append(QLatin1Char(' '));
        } else {
            cleaned.append(ch);
        }
    }
    return cleaned.simplified().left(MaxNameLength).trimmed();
}

QString UserProfileService::configDirectory() const
{
    if (!m_configDirectoryOverride.isEmpty())
        return m_configDirectoryOverride;
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

void UserProfileService::setConfigDirectory(const QString &path)
{
    m_configDirectoryOverride = QDir::cleanPath(path);
    m_loaded = false;
    ensureLoaded();
    emit profileChanged();
}

QString UserProfileService::profilePath() const
{
    return QDir(configDirectory()).filePath(QStringLiteral("profile.json"));
}

void UserProfileService::ensureLoaded() const
{
    if (m_loaded)
        return;
    m_loaded = true;
    loadProfile();
}

void UserProfileService::loadProfile() const
{
    m_displayName.clear();
    m_onboardingCompleted = false;

    QFile file(profilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QByteArray payload = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return;

    const QJsonObject obj = doc.object();
    m_onboardingCompleted = obj.value(QStringLiteral("onboardingCompleted")).isBool()
        && obj.value(QStringLiteral("onboardingCompleted")).toBool();
    const QJsonValue nameValue = obj.value(QStringLiteral("name"));
    if (nameValue.isString())
        m_displayName = sanitizeName(nameValue.toString());
}

bool UserProfileService::saveProfile() const
{
    const QString dirPath = configDirectory();
    if (dirPath.isEmpty())
        return false;
    if (!QDir().mkpath(dirPath))
        return false;

    QJsonObject obj;
    obj.insert(QStringLiteral("name"), m_displayName);
    obj.insert(QStringLiteral("onboardingCompleted"), m_onboardingCompleted);
    obj.insert(QStringLiteral("updatedAt"),
               QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    QSaveFile file(profilePath());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString UserProfileService::displayName() const
{
    ensureLoaded();
    return m_displayName;
}

bool UserProfileService::onboardingCompleted() const
{
    ensureLoaded();
    return m_onboardingCompleted;
}

bool UserProfileService::needsOnboarding() const
{
    return !onboardingCompleted();
}

QString UserProfileService::placeholderText() const
{
    ensureLoaded();
    if (!m_displayName.isEmpty()) {
        return QStringLiteral("Nasıl yardımcı olabilirim, %1.")
            .arg(m_displayName);
    }
    return QStringLiteral("Nasıl yardımcı olabilirim?");
}

bool UserProfileService::saveName(const QString &rawName)
{
    ensureLoaded();
    m_displayName = sanitizeName(rawName);
    m_onboardingCompleted = true;
    const bool saved = saveProfile();
    emit profileChanged();
    return saved;
}

bool UserProfileService::skipOnboarding()
{
    ensureLoaded();
    m_displayName.clear();
    m_onboardingCompleted = true;
    const bool saved = saveProfile();
    emit profileChanged();
    return saved;
}
