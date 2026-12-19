#include "audiocapture.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QAudioSource>
#include <QMediaDevices>
#else
#include <QAudioDeviceInfo>
#include <QAudioInput>
#endif
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QTimer>

#include <limits>

AudioCapture::AudioCapture(QObject *parent)
    : QObject(parent)
{
}

AudioCapture::~AudioCapture()
{
    cancel();
}

bool AudioCapture::start()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const auto device = QMediaDevices::defaultAudioInput();
#else
    const auto device = QAudioDeviceInfo::defaultInputDevice();
#endif
    if (device.isNull() || !m_directory.isValid()) {
        m_error = tr("No microphone input or recording directory is available.");
        return false;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    m_format.setSampleFormat(QAudioFormat::Int16);
    m_format.setChannelCount(1);
    m_format.setSampleRate(48000);
    if (!device.isFormatSupported(m_format)) {
        m_format = device.preferredFormat();
        m_format.setSampleFormat(QAudioFormat::Int16);
    }
    if (!device.isFormatSupported(m_format)) {
#else
    m_format.setCodec("audio/pcm");
    m_format.setSampleType(QAudioFormat::SignedInt);
    m_format.setSampleSize(16);
    m_format.setByteOrder(QAudioFormat::LittleEndian);
    m_format.setSampleRate(48000);
    m_format.setChannelCount(1);
    if (!device.isFormatSupported(m_format))
        m_format = device.nearestFormat(m_format);
    if (!m_format.isValid() || m_format.codec() != "audio/pcm" ||
            m_format.byteOrder() != QAudioFormat::LittleEndian ||
            m_format.sampleSize() != 16 || m_format.sampleType() != QAudioFormat::SignedInt) {
#endif
        m_error = tr("The selected microphone does not support 16-bit PCM capture.");
        return false;
    }

    const auto name = QDateTime::currentDateTime().toString("'Recording' yyyy-MM-dd HH.mm.ss.zzz'.wav'");
    m_output.setFileName(QDir(m_directory.path()).filePath(name));
    if (!m_output.open(QIODevice::ReadWrite) || m_output.write(QByteArray(44, '\0')) != 44) {
        m_error = tr("Could not write the temporary recording.");
        return false;
    }

    m_input = new RecordingSource(device, m_format, this);
    connect(m_input, &RecordingSource::stateChanged, this, [this](QAudio::State state) {
        if (state == QAudio::StoppedState && m_input->error() != QAudio::NoError) {
            QTimer::singleShot(0, this, [this] {
                emit captureFailed(tr("Microphone capture stopped. Check microphone access and the selected device."));
            });
        }
    });
    m_input->start(&m_output);
    if (m_input->error() != QAudio::NoError) {
        m_error = tr("Could not start microphone capture. Check microphone access in system settings.");
        cancel();
        return false;
    }
    return true;
}

QString AudioCapture::finish()
{
    if (!m_input || !m_output.isOpen())
        return {};
    m_input->disconnect(this);
    m_input->stop();
    const qint64 bytes = m_output.size() - 44;
    if (bytes <= 0 || bytes > std::numeric_limits<quint32>::max() - 36 || !m_output.seek(0)) {
        m_error = tr("The recording contains no usable audio.");
        cancel();
        return {};
    }

    const quint16 block = quint16(2 * m_format.channelCount());
    QDataStream header(&m_output);
    header.setByteOrder(QDataStream::LittleEndian);
    header.writeRawData("RIFF", 4);
    header << quint32(36 + bytes);
    header.writeRawData("WAVEfmt ", 8);
    header << quint32(16) << quint16(1) << quint16(m_format.channelCount())
           << quint32(m_format.sampleRate()) << quint32(m_format.sampleRate() * block)
           << block << quint16(16);
    header.writeRawData("data", 4);
    header << quint32(bytes);
    const bool success = header.status() == QDataStream::Ok && m_output.flush();
    m_output.close();
    if (!success) {
        m_error = tr("Could not finalize the recording.");
        cancel();
        return {};
    }
    return m_output.fileName();
}

void AudioCapture::cancel()
{
    if (m_input) {
        m_input->disconnect(this);
        m_input->stop();
    }
    if (m_output.isOpen())
        m_output.close();
    if (!m_output.fileName().isEmpty())
        m_output.remove();
}

qint64 AudioCapture::durationMs(const QString &path)
{
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly))
        return 0;
    const auto header = input.read(44);
    if (!header.startsWith("RIFF") || header.mid(8, 8) != "WAVEfmt " ||
            header.mid(36, 4) != "data")
        return 0;
    QDataStream stream(header);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.skipRawData(28);
    quint32 bytesPerSecond;
    quint32 samples;
    stream >> bytesPerSecond;
    stream.skipRawData(8);
    stream >> samples;
    return bytesPerSecond ? qint64(samples) * 1000 / bytesPerSecond : 0;
}
