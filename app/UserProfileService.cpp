#include "UserProfileService.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

namespace
{
constexpr int MaxNameLength = 40;

QString foldTurkish(const QString &input)
{
    QString folded;
    folded.reserve(input.size());
    for (const QChar ch : input) {
        switch (ch.unicode()) {
        case 0x015f: // ş
        case 0x015e: // Ş
            folded.append(QLatin1Char('s'));
            break;
        case 0x011f: // ğ
        case 0x011e: // Ğ
            folded.append(QLatin1Char('g'));
            break;
        case 0x00fc: // ü
        case 0x00dc: // Ü
            folded.append(QLatin1Char('u'));
            break;
        case 0x00f6: // ö
        case 0x00d6: // Ö
            folded.append(QLatin1Char('o'));
            break;
        case 0x00e7: // ç
        case 0x00c7: // Ç
            folded.append(QLatin1Char('c'));
            break;
        case 0x0130: // İ
        case 0x0131: // ı
            folded.append(QLatin1Char('i'));
            break;
        default:
            folded.append(ch);
            break;
        }
    }
    return folded.toLower().simplified();
}

bool isValidPetKind(const QString &kind)
{
    return kind == QStringLiteral("cat")
        || kind == QStringLiteral("fox")
        || kind == QStringLiteral("frog");
}

QVariantMap noPetCommand()
{
    return QVariantMap{
        {QStringLiteral("active"), false},
        {QStringLiteral("action"), QString()},
        {QStringLiteral("petKind"), QString()},
    };
}

QVariantMap petCommand(const QString &action, const QString &petKind)
{
    return QVariantMap{
        {QStringLiteral("active"), true},
        {QStringLiteral("action"), action},
        {QStringLiteral("petKind"), petKind},
    };
}
} // namespace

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
    QString result = cleaned.simplified();
    if (result.size() > MaxNameLength) {
        qsizetype cut = MaxNameLength;
        if (cut > 0 && result.at(cut - 1).isHighSurrogate())
            --cut;
        result.truncate(cut);
    }
    return result.trimmed();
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
    m_petEnabled = true;
    m_petKind = QStringLiteral("cat");
    m_effectsEnabled = true;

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

    const QJsonValue petEnabledValue = obj.value(QStringLiteral("petEnabled"));
    if (petEnabledValue.isBool())
        m_petEnabled = petEnabledValue.toBool();
    const QJsonValue petKindValue = obj.value(QStringLiteral("petKind"));
    if (petKindValue.isString() && isValidPetKind(petKindValue.toString()))
        m_petKind = petKindValue.toString();
    const QJsonValue effectsEnabledValue = obj.value(QStringLiteral("effectsEnabled"));
    if (effectsEnabledValue.isBool())
        m_effectsEnabled = effectsEnabledValue.toBool();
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
    obj.insert(QStringLiteral("petEnabled"), m_petEnabled);
    obj.insert(QStringLiteral("petKind"), m_petKind);
    obj.insert(QStringLiteral("effectsEnabled"), m_effectsEnabled);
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

bool UserProfileService::petEnabled() const
{
    ensureLoaded();
    return m_petEnabled;
}

QString UserProfileService::petKind() const
{
    ensureLoaded();
    return m_petKind;
}

bool UserProfileService::effectsEnabled() const
{
    ensureLoaded();
    return m_effectsEnabled;
}

bool UserProfileService::setPetEnabled(bool enabled)
{
    ensureLoaded();
    m_petEnabled = enabled;
    const bool saved = saveProfile();
    emit profileChanged();
    return saved;
}

bool UserProfileService::setPetKind(const QString &kind)
{
    ensureLoaded();
    const QString normalized = kind.trimmed().toLower();
    if (!isValidPetKind(normalized))
        return false;
    m_petKind = normalized;
    const bool saved = saveProfile();
    emit profileChanged();
    return saved;
}

bool UserProfileService::setEffectsEnabled(bool enabled)
{
    ensureLoaded();
    m_effectsEnabled = enabled;
    const bool saved = saveProfile();
    emit profileChanged();
    return saved;
}

QVariantMap UserProfileService::parsePetCommand(const QString &query)
{
    const QString normalized = foldTurkish(query);
    if (normalized.isEmpty())
        return noPetCommand();

    static const QSet<QString> openCommands = {
        QStringLiteral("pet"),
        QStringLiteral("yoldas"),
        QStringLiteral("pet ayar"),
        QStringLiteral("pet ayarlari"),
        QStringLiteral("yoldas ayar"),
        QStringLiteral("yoldas ayarlari"),
        QStringLiteral("efekt"),
        QStringLiteral("efektler"),
    };

    if (openCommands.contains(normalized))
        return petCommand(QStringLiteral("open"), QString());

    if (normalized == QStringLiteral("pet kedi")
        || normalized == QStringLiteral("yoldas kedi")) {
        return petCommand(QStringLiteral("select"), QStringLiteral("cat"));
    }
    if (normalized == QStringLiteral("pet tilki")
        || normalized == QStringLiteral("yoldas tilki")) {
        return petCommand(QStringLiteral("select"), QStringLiteral("fox"));
    }
    if (normalized == QStringLiteral("pet kurbaga")
        || normalized == QStringLiteral("yoldas kurbaga")) {
        return petCommand(QStringLiteral("select"), QStringLiteral("frog"));
    }

    if (normalized == QStringLiteral("pet ac")
        || normalized == QStringLiteral("yoldas ac")) {
        return petCommand(QStringLiteral("enable"), QString());
    }
    if (normalized == QStringLiteral("pet kapat")
        || normalized == QStringLiteral("pet kapa")
        || normalized == QStringLiteral("yoldas kapat")
        || normalized == QStringLiteral("yoldas kapa")) {
        return petCommand(QStringLiteral("disable"), QString());
    }

    return noPetCommand();
}

QVariantMap UserProfileService::matchPetCommand(const QString &query) const
{
    return parsePetCommand(query);
}
