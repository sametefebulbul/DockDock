#pragma once

#include <QObject>
#include <QString>

class UserProfileService final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString displayName READ displayName NOTIFY profileChanged)
    Q_PROPERTY(bool onboardingCompleted READ onboardingCompleted NOTIFY profileChanged)
    Q_PROPERTY(bool needsOnboarding READ needsOnboarding NOTIFY profileChanged)
    Q_PROPERTY(QString placeholderText READ placeholderText NOTIFY profileChanged)

public:
    explicit UserProfileService(QObject *parent = nullptr);
    ~UserProfileService() override;

    static QString sanitizeName(const QString &raw);

    QString displayName() const;
    bool onboardingCompleted() const;
    bool needsOnboarding() const;
    QString placeholderText() const;

    QString configDirectory() const;
    void setConfigDirectory(const QString &path);

    Q_INVOKABLE bool saveName(const QString &rawName);
    Q_INVOKABLE bool skipOnboarding();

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

    QString m_configDirectoryOverride;
};
