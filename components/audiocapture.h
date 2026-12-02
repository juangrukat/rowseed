#ifndef AUDIOCAPTURE_H
#define AUDIOCAPTURE_H

#include <QAudioFormat>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>

class QAudioInput;

class AudioCapture : public QObject
{
    Q_OBJECT

public:
    explicit AudioCapture(QObject *parent = nullptr);
    ~AudioCapture() override;
    bool start();
    QString finish();
    void cancel();
    QString errorText() const { return m_error; }
    static qint64 durationMs(const QString &path);

signals:
    void captureFailed(const QString &error);

private:
    QTemporaryDir m_directory;
    QFile m_output;
    QAudioFormat m_format;
    QAudioInput *m_input = nullptr;
    QString m_error;
};

#endif
