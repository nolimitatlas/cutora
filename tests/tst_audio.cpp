#include "audio/mixer.h"
#include "edit/operations.h"
#include "fixtures.h"
#include "media/probe.h"
#include <QRandomGenerator>
#include <QtTest>
#include "audio/device.h"
#include <thread>
#ifdef Q_OS_WIN
#include <objbase.h>
#endif
using namespace cutora;

class TestAudio : public QObject {
    Q_OBJECT
    Project p;
    QString id;
    std::vector<float> out;

    void load(const char *file, double seconds)
    {
        p = Project::create("t", 320, 180, {30, 1});
        p.media.append(*probeMedia(fixture(file)));
        id = ops::addClip(p, ops::clipFromMedia(p, p.media[0], fromSeconds(seconds)), p.mainTrack(), 0, {});
        QVERIFY(!id.isEmpty());
    }
    void set(const char *k, double v) { p.clip(id)->params[k] = Param{v, {}}; }
    // Renders in pieces of `block`, as playback does.
    const std::vector<float> &run(double from, double seconds, int block = 1024)
    {
        AudioMixer m;
        const qint64 a = qint64(from * 48000);
        const int n = int(seconds * 48000);
        out.assign(size_t(n) * 2, 0.f);
        for (int i = 0; i < n; i += block)
            m.render(p, a + i, std::min(block, n - i), out.data() + i * 2);
        return out;
    }
    static double rms(const std::vector<float> &x, int from, int n)
    {
        double s = 0;
        for (int i = from; i < from + n; ++i)
            s += x[i * 2] * x[i * 2];
        return std::sqrt(s / n);
    }
    // Frequency of the left channel from its rising zero crossings.
    static double pitch(const std::vector<float> &x, int from, int n)
    {
        double first = -1, last = 0;
        int count = 0;
        for (int i = from + 1; i < from + n; ++i)
            if (x[i * 2 - 2] < 0 && x[i * 2] >= 0) {
                last = i - x[i * 2] / (x[i * 2] - x[i * 2 - 2]);
                if (first < 0)
                    first = last;
                else
                    ++count;
            }
        return count / (last - first) * 48000;
    }
    static QList<double> clicks(const std::vector<float> &x)
    {
        QList<double> at;
        for (size_t i = 0; i < x.size() / 2; ++i)
            if (std::abs(x[i * 2]) > 0.25 && (at.isEmpty() || i / 48000. - at.last() > 0.15))
                at << i / 48000.;
        return at;
    }

private slots:
    void untouchedSoundIsUntouched()
    {
        load("tone.wav", 10);
        run(1.0, 2.0);
        for (int i = 0; i < 96000; ++i) {
            const double t = 1 + i / 48000.;
            QVERIFY(std::abs(out[i * 2] - 0.5 * std::sin(2 * M_PI * 440 * t)) < 2e-3);
        }
    }
    void blockSizeDoesNotMatter()
    {
        load("tone.mp3", 10);
        ops::setSpeedCurve(p, id, {{0, 1}, {0.5, 3}, {1, 0.7}}, {});
        for (const char *k : {"denoise", "enhance", "compress"})
            set(k, 0.5);
        const std::vector<float> a = run(0, 3, 480), b = run(0, 3, 7777);
        for (size_t i = 0; i < a.size(); ++i)
            QVERIFY2(std::abs(a[i] - b[i]) < 1e-4, qPrintable(QString::number(i)));
    }
    void speedKeepsPitch()
    {
        for (double s : {0.5, 0.8, 1.5, 3.0}) {
            load("tone.wav", 12);
            ops::setSpeed(p, id, s, {});
            run(1, 2);
            QVERIFY2(std::abs(pitch(out, 0, 96000) - 440) < 3, qPrintable(QString("%1x: %2 Hz").arg(s).arg(pitch(out, 0, 96000))));
            QVERIFY2(std::abs(rms(out, 0, 96000) - 0.3535) < 0.03, qPrintable(QString("%1x: %2").arg(s).arg(rms(out, 0, 96000))));
            p.clip(id)->keepPitch = false;
            run(1, 2);
            QVERIFY(std::abs(pitch(out, 0, 96000) - 440 * s) < 3);
        }
    }
    void pitchControl()
    {
        load("tone.wav", 10);
        set("pitch", 12);
        run(1, 2);
        QVERIFY2(std::abs(pitch(out, 0, 96000) - 880) < 6, qPrintable(QString::number(pitch(out, 0, 96000))));
    }
    void reversePlaysBackwards()
    {
        load("bframes.mp4", 4); // clicks at 0, 1, 2, 3 s, each 10 ms long
        p.clip(id)->reverse = true;
        run(0, 4);
        const QList<double> c = clicks(out);
        QVERIFY(c.size() >= 3);
        QVERIFY2(std::abs(c[0] - 1) < 0.03, qPrintable(QString::number(c[0])));
    }
    // The picture and the sound must follow the same curve to the end.
    void curvesStayInSync()
    {
        load("bframes.mp4", 9);
        ops::setSpeedCurve(p, id, {{0, 0.6}, {0.3, 2.5}, {0.55, 0.5}, {1, 1.8}}, {});
        const Clip c = *p.clip(id);
        run(0, toSeconds(c.duration));
        const QList<double> heard = clicks(out);
        // Time compression drops material, so a 10 ms click may fall into a gap.
        QVERIFY2(heard.size() >= 7, qPrintable(QString::number(heard.size())));
        for (double at : heard) {
            const double src = toSeconds(c.sourceTime(fromSeconds(at)));
            QVERIFY2(std::abs(src - std::round(src)) < 0.03, qPrintable(QString("heard at %1, source %2").arg(at).arg(src)));
        }
    }
    void volumeFadesAndPan()
    {
        load("tone.wav", 6);
        set("volume", 0.5);
        set("fadeIn", 2);
        run(0, 6);
        QVERIFY(rms(out, 0, 4800) < 0.03);
        QVERIFY(std::abs(rms(out, 48000 * 3, 48000) - 0.177) < 0.004);
        set("pan", 1);
        run(3, 1);
        QVERIFY(rms(out, 1000, 40000) < 1e-3);
        p.clip(id)->params["volume"].setKey(0, 0, 0, Easing::Linear);
        p.clip(id)->params["volume"].setKey(4 * kSecond, 1, 0, Easing::Linear);
        p.clip(id)->params.remove("fadeIn");
        p.clip(id)->params.remove("pan");
        run(0, 4);
        QVERIFY(std::abs(rms(out, 96000 - 2400, 4800) - 0.177) < 0.006);
    }
    void transitionCrossfadesEvenly()
    {
        load("tone.wav", 3);
        const QString b = ops::split(p, id, fromSeconds(1.5));
        p.clip(b)->transition = {"fade", kSecond, {}, {}};
        run(0, 3);
        for (int i = 0; i < 28; ++i)
            QVERIFY2(rms(out, 4800 * i + 2400, 4800) > 0.33, qPrintable(QString::number(i)));
    }
    void loudMixNeverClips()
    {
        load("tone.wav", 3);
        set("volume", 4);
        run(0, 3);
        float peak = 0;
        for (float x : out)
            peak = std::max(peak, std::abs(x));
        QVERIFY2(peak <= 0.99f, qPrintable(QString::number(peak)));
        QVERIFY(peak > 0.9f);
    }
    void noiseReduction()
    {
        // A tone that starts halfway through steady hiss.
        QFile f(CUTORA_OUT "/hiss.raw");
        dsp::NoiseReducer nr;
        QRandomGenerator rng(1);
        std::vector<float> x(48000 * 8);
        for (int i = 0; i < 48000 * 4; ++i) {
            const float n = float((rng.generateDouble() - 0.5) * 0.08), s = i > 96000 ? float(0.3 * std::sin(2 * M_PI * 700 * i / 48000.)) : 0.f;
            x[i * 2] = x[i * 2 + 1] = n + s;
        }
        const double before = rms(x, 48000, 40000);
        nr.run(x.data(), 48000 * 4, 0.8);
        const double noise = rms(x, 48000, 40000), tone = rms(x, 130000, 40000);
        QVERIFY2(noise < before * 0.2, qPrintable(QString("%1 -> %2").arg(before).arg(noise)));
        QVERIFY2(std::abs(tone - 0.212) < 0.03, qPrintable(QString::number(tone)));
    }
    void equalizer()
    {
        load("tone.wav", 4);
        run(1, 1);
        const double plain = rms(out, 0, 48000);
        set("eqLow", 12);
        run(1, 1);
        QVERIFY(rms(out, 9600, 30000) > plain * 1.05);
        set("eqLow", 0);
        set("eqHigh", 12);
        run(1, 1);
        QVERIFY(std::abs(rms(out, 9600, 30000) / plain - 1) < 0.05);
    }

    // The real sound card, on a thread whose COM is already single-threaded, as Qt's main thread is.
    // miniaudio once ended that COM session, unloading the sound DLL and crashing at startup.
    void realDeviceKeepsCom()
    {
#ifdef Q_OS_WIN
        QVERIFY(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
#endif
        qunsetenv("CUTORA_AUDIO");
        std::atomic<int> asked = 0;
        {
            AudioOutput o;
            if (!o.open([&](float *out, int n) { std::fill(out, out + n * 2, 0.f); asked += n; }))
                QSKIP("no sound card on this machine");
            o.start();
            QTRY_VERIFY_WITH_TIMEOUT(asked > 4800, 3000);
            o.stop();
        }
#ifdef Q_OS_WIN
        QCOMPARE(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), S_FALSE); // still on: S_OK would mean it had ended
        CoUninitialize();
        CoUninitialize();
#endif
    }
};
QTEST_GUILESS_MAIN(TestAudio)
#include "tst_audio.moc"
