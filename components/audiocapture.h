#ifndef AUDIOCAPTURE_H
#define AUDIOCAPTURE_H

#include <QAudioFormat>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
class QAudioSource;
using RecordingSource = QAudioSource;
#else
class QAudioInput;
using RecordingSource = QAudioInput;
#endif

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
    RecordingSource *m_input = nullptr;
    QString m_error;
};

#endif
