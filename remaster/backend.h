#pragma once

#include <QImage>
#include <QString>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

// One loaded core per process. Call from the same thread throughout.
struct ActorPack;
class Backend {
public:
    Backend();
    ~Backend();
#ifdef SINGLEDECK_NATIVE
    void setHighDetail(bool enabled);
    bool gameplayOnTouch() const;
    void paintEnhanced(QPainter &p, QRect target) const;
    const QImage &enhancedTop() const;
    const QImage &enhancedInk(QRect &cells) const;
#endif

    bool open(QString corePath, QString romPath, QString dataDir, QString &error,
              bool highResolution = false, int scale = 3);
    // Libretro joypad bits. Negative touch coordinates release the DS stylus.
    // The image stacks both screens at 1×, 3×, or 4×. With direct presentation
    // the image instead contains only the lower screen at native size.
    QImage run(unsigned buttons, int touchX, int touchY, bool illustrated = true);
    bool loadActors(const QString &directory, QString &error, bool wiiAnimations = false, bool wiiKoopas = false);
    bool toggleEffect(int effect);
    void setSpriteEnemies(bool enabled);
    bool spriteEnemies() const;
    const ActorPack *actors() const;
    void setDirect(bool enabled);
    // Both display calls require the same current consumer OpenGL context.
    // Call endDisplay after submitting draws if beginDisplay returned a texture.
    unsigned beginDisplay();
    void endDisplay();
    double fps() const;
    double sampleRate() const;
    QString lastError() const;
    bool flush(QString &error);

    // Interleaved signed 16-bit stereo, with the length in stereo frames.
    std::function<void(const int16_t *, size_t)> audio;

private:
    struct State;
    std::unique_ptr<State> state;
};
