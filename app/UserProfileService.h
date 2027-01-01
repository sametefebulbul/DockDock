#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class UserProfileService final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString displayName READ displayName NOTIFY profileChanged)
    Q_PROPERTY(bool onboardingCompleted READ onboardingCompleted NOTIFY profileChanged)
    Q_PROPERTY(bool needsOnboarding READ needsOnboarding NOTIFY profileChanged)
    Q_PROPERTY(QString placeholderText READ placeholderText NOTIFY profileChanged)
    Q_PROPERTY(bool petEnabled READ petEnabled WRITE setPetEnabled NOTIFY profileChanged)
    Q_PROPERTY(QString petKind READ petKind WRITE setPetKind NOTIFY profileChanged)
    Q_PROPERTY(bool effectsEnabled READ effectsEnabled WRITE setEffectsEnabled NOTIFY profileChanged)

public:
    explicit UserProfileService(QObject *parent = nullptr);
    ~UserProfileService() override;

    static QString sanitizeName(const QString &raw);
    static QVariantMap parsePetCommand(const QString &query);

    QString displayName() const;
    bool onboardingCompleted() const;
    bool needsOnboarding() const;
    QString placeholderText() const;
    bool petEnabled() const;
    QString petKind() const;
    bool effectsEnabled() const;

    QString configDirectory() const;
    void setConfigDirectory(const QString &path);

    Q_INVOKABLE bool saveName(const QString &rawName);
    Q_INVOKABLE bool skipOnboarding();
    Q_INVOKABLE bool setPetEnabled(bool enabled);
    Q_INVOKABLE bool setPetKind(const QString &kind);
    Q_INVOKABLE bool setEffectsEnabled(bool enabled);
    Q_INVOKABLE QVariantMap matchPetCommand(const QString &query) const;

signals:
    void profileChanged();

private:
    void ensureLoaded() const;
    void loadProfile() const;
    bool saveProfile() const;
    QString profilePath() const;

    mutable bool m_loaded = false;
    mutable QString m_displayName;
    mutable bool m_onboardingCompleted = false;
    mutable bool m_petEnabled = true;
    mutable QString m_petKind = QStringLiteral("cat");
    mutable bool m_effectsEnabled = true;

    QString m_configDirectoryOverride;
};
