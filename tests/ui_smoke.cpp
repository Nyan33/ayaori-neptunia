// SPDX-License-Identifier: AGPL-3.0-only
#include "ui/editor.hpp"

#include <QAbstractButton>
#include <QApplication>
#include <QDial>
#include <QDir>
#include <QComboBox>
#include <QAbstractItemView>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTest>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <vector>

using namespace neptunia;
namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr,"Neptunia editor: %s\n",message);
        std::exit(1);
    }
}

using Audio = std::vector<float>;

// For a repeatable GUI probe, excite a fundamental and its harmonics. This runs
// actual DSP in a test-owned engine, not a stand-in data model or live input.
Audio render(Engine& engine, Editor& editor, const Parameters& p,
             double frequency=220., int midi=64) {
    constexpr int frames = 24000;
    Audio source(2*frames), wet(2*frames);
    for (int i=0; i<frames; ++i) {
        const double a = 2*std::numbers::pi*frequency*i/48000.;
        const float x = float(.42*std::sin(a)+.21*std::sin(3*a)+.11*std::sin(6*a));
        source[i*2] = source[i*2+1] = x;
    }
    engine.reset();
    engine.setParameters(p);
    if (midi>=0) engine.noteOn(1,float(midi));
    for (int i=0; i<frames; i+=128)
        engine.process(source.data()+2*i,wet.data()+2*i,std::min(128,frames-i));
    const auto t = engine.telemetry();
    require(t.voiced && t.midiNote==midi && std::abs(t.inputHz-frequency)<1,"DSP → panel");
    editor.setTelemetry(t);
    return wet;
}
double strength(const Audio& y, double hz) {
    double s=0,c=0;
    for (int i=12000;i<24000;++i) {
        const double a = 2*std::numbers::pi*hz*i/48000.;
        s += y[2*i]*std::sin(a);
        c += y[2*i]*std::cos(a);
    }
    return std::hypot(s,c)/6000.;
}
}

int main(int argc, char** argv) {
    QApplication app(argc,argv);
    Editor w;
#ifdef NEPTUNIA_SKIN_TEST
    if (qEnvironmentVariableIntValue("NEPTUNIA_TEST_SKIN")==1)
        require(w.property("hasNeptuniaSkin").toBool(),"complete runtime artwork");
#endif
    const QDir output(argc>1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("proof"));
    require(QDir().mkpath(output.path()),"output directory");
    const auto save = [&](const char* name) {
        QApplication::processEvents();
        require(w.grab().save(output.filePath(QString::fromLatin1(name))),"write PNG");
    };
    w.resize(720,410);
    w.show();
    QApplication::processEvents();
    auto pitch = w.findChild<QDial*>("neptuniaPitch");
    auto formant = w.findChild<QDial*>("neptuniaFormant");
    auto formantValue = w.findChild<QDoubleSpinBox*>("neptuniaFormantValue");
    auto port = w.findChild<QSpinBox*>("neptuniaPort");
    auto next = w.findChild<QAbstractButton*>("neptuniaNext");
    auto prev = w.findChild<QAbstractButton*>("neptuniaPrevious");
    auto chromatic = w.findChild<QAbstractButton*>("neptuniaChromatic");
    auto tonic = w.findChild<QComboBox*>("neptuniaTonic");
    auto scale = w.findChild<QComboBox*>("neptuniaScale");
    require(tonic && tonic->count()==12 && scale && scale->count()==4,"tonic and scale");
    require(tonic->accessibleName()=="Tonic" && scale->accessibleName()=="Scale",
            "screen reader selector names");
    require(pitch && formant && formantValue && port && prev && next && chromatic,"controls");
    int begins=0,ends=0,edits=0,cancels=0,midiPort=0;
    Parameters patch{};
    w.onBeginEdit = [&]{++begins;};
    w.onEndEdit = [&]{++ends;};
    w.onCancelEdit = [&]{++cancels; patch=w.parameters();};
    w.onEdited = [&](const Parameters& p,int n){patch=p;midiPort=n;++edits;};
    w.setParameters({});
    w.setPort(-1);
    require(!prev->isEnabled() && port->value()==1 && !edits,"port 1 floor");
    w.setPort(999);
    require(!next->isEnabled() && port->value()==256 && !edits,"port 256 ceiling");
    w.setPort(11);
    QTest::mouseClick(next,Qt::LeftButton);
    require(midiPort==12 && begins==1 && ends==1,"port click");
    QTest::mouseClick(chromatic,Qt::LeftButton);
    require(patch.chromatic,"chromatic event");
    // A +52 cent deviation is closer to A#3, but still inside the DSP's
    // hysteresis zone for an already active A3 chromatic target.
    Telemetry edge{};
    edge.inputHz=226.71f;
    edge.voiced=true;
    edge.chromaticNote=57;
    w.setTelemetry(edge);
    require(w.accessibleDescription().contains("Target: A3"),"hold chromatic target");
    w.setTelemetry({});
    QTest::mouseClick(chromatic,Qt::LeftButton);
    require(!patch.chromatic,"MIDI only");
    save("Neptunia-compact.png");

    const QPoint start = pitch->rect().center();
    const int before = begins;
    QTest::mousePress(pitch,Qt::LeftButton,{},start);
    QTest::mouseMove(pitch,start-QPoint(0,20));
    QTest::mouseRelease(pitch,Qt::LeftButton,{},start-QPoint(0,35));
    require(patch.transposeSemitones>2 && patch.formantSemitones==0,"drag pitch alone");
    require(begins==before+1 && ends==begins,"one undo boundary per drag");
    const float prior = patch.transposeSemitones;
    QTest::mousePress(pitch,Qt::LeftButton,{},start);
    QTest::mouseMove(pitch,start+QPoint(0,28));
    QTest::keyClick(pitch,Qt::Key_Escape);
    QTest::mouseRelease(pitch,Qt::LeftButton,{},start+QPoint(0,28));
    require(patch.transposeSemitones==prior && cancels==1,"cancel gesture");
    QTest::mousePress(pitch,Qt::LeftButton,{},start);
    QTest::mouseMove(pitch,start+QPoint(0,20));
    QTest::keyClick(pitch,Qt::Key_Z,Qt::ControlModifier);
    QTest::mouseRelease(pitch,Qt::LeftButton,{},start+QPoint(0,20));
    require(patch.transposeSemitones==prior && cancels==2,"undo while dragging");
    QTest::mouseDClick(pitch,Qt::LeftButton);
    require(patch.transposeSemitones==0,"reset pitch");
    auto* touch = QTest::createTouchDevice();
    QTest::touchEvent(pitch,touch).press(0,start,pitch);
    QTest::touchEvent(pitch,touch).move(0,start-QPoint(0,29),pitch);
    QTest::touchEvent(pitch,touch).release(0,start-QPoint(0,29),pitch);
    require(patch.transposeSemitones>2,"touch pitch control");
    QTest::mouseDClick(pitch,Qt::LeftButton);
    QTest::keyClick(formant,Qt::Key_Left,Qt::ShiftModifier);
    require(std::abs(patch.formantSemitones+.01f)<1e-5,"fine increment");
    formantValue->setValue(0);
    for (auto id : {"neptuniaCorrection","neptuniaSpeed","neptuniaGlide"}) {
        auto dial = w.findChild<QDial*>(id);
        require(dial && !dial->accessibleName().isEmpty(),"accessible parameter");
        const int initial = dial->value();
        QTest::keyClick(dial,Qt::Key_Left);
        require(dial->value()<initial,"secondary parameter edit");
        QTest::mouseDClick(dial,Qt::LeftButton);
        require(dial->value()==initial,"secondary reset");
    }
    Engine engine;
    require(engine.prepare(48000),"prepare");
    w.resize(1120,638);
    pitch->setFocus();
    pitch->clearFocus();
    const auto reference=render(engine,w,patch);
    require(strength(reference,329.628)>.18,"A3 to E4");
    QTest::keyClick(pitch,Qt::Key_Right);
    require(patch.transposeSemitones==1 && !patch.formantSemitones,"one semitone");
    const auto transposed=render(engine,w,patch);
    require(strength(transposed,349.228)>.18 && strength(transposed,329.628)<.06,
            "Pitch control shifts real output to F4");
    formantValue->setValue(-3.25);
    const auto shaped=render(engine,w,patch);
    require(strength(shaped,349.228)>.08 && strength(shaped,329.628)<.06,
            "Formant preserves F4");
    double difference=0;
    for(int i=24000; i<48000; ++i) difference+=std::abs(shaped[i]-transposed[i]);
    require(difference/24000>.001,"Formant changes spectral content");
    require(patch.transposeSemitones==1 && formant->value()==-325,"independent controls");
    require(w.accessibleDescription().contains("E4"),"held MIDI vs transposed output");
    save("Neptunia-Qt.png");
    tonic->setFocus();
    QTest::keyClick(tonic,Qt::Key_End);
    require(patch.tonic==11 && patch.scale==0,"store tonic in Chromatic");
    QTest::keyClick(tonic,Qt::Key_Tab);
    require(scale->hasFocus(),"tab from tonic to scale");
    const int priorChanges=begins;
    QTest::keyClick(scale,Qt::Key_Down);
    require(patch.scale==1 && begins==priorChanges+1 && begins==ends+cancels,
            "one scale, one edit");
    QTest::keyClick(scale,Qt::Key_End);
    require(patch.scale==3 && patch.tonic==11,"harmonic minor");
    QTest::keyClick(scale,Qt::Key_Home);
    require(patch.scale==0 && patch.tonic==11 && !patch.chromatic
            && tonic->isEnabled() && chromatic->isEnabled(),"no reset or disabled controls");
    require(patch.transposeSemitones==1 && patch.formantSemitones==-3.25f,
            "selecting a scale does not touch offsets");
    const int restoreCount=edits;
    Parameters recalled{};
    recalled.tonic=6;
    recalled.scale=2;
    w.setParameters(recalled);
    require(tonic->currentText()=="F#" && scale->currentText()=="Natural Minor"
            && edits==restoreCount,"host recall without edit echo");
    QTest::mouseClick(chromatic,Qt::LeftButton);
    chromatic->clearFocus();
    require(patch.chromatic && patch.tonic==6 && patch.scale==2,"enable Auto");
    const auto automatic=render(engine,w,patch,238.,-1);
    require(engine.telemetry().chromaticNote==59 && strength(automatic,246.94)>.15,
            "F# natural minor maps sharp A#3 to B3");
    save("Neptunia-Auto.png");
    const auto outside=render(engine,w,patch,238.,67);
    require(engine.telemetry().chromaticNote<0 && strength(outside,392.)>.15
            && w.accessibleDescription().contains("MIDI override"),
            "MIDI G4 outside selected F# natural minor has priority");
    save("Neptunia-MIDI.png");
    w.resize(720,410);
    const auto returned=render(engine,w,patch,238.,-1);
    require(strength(returned,246.94)>.15 && w.accessibleDescription().contains("Auto target"),
            "return to scale after MIDI");
    save("Neptunia-Auto-compact.png");
    w.setTelemetry({});
    const int humanEdits=edits;
    w.setParameters({});
    w.setTarget(72);
    w.setTelemetry({});
    require(edits==humanEdits && pitch->value()==0,"no host echo");
    require(begins==ends+cancels,"balanced transactions");
    std::printf("Neptunia: skin=%d; port=%d, drag/cancel/reset, five dials; "
        "A3 to E4 to F4, formant mean difference %.5f.\n",
        int(w.property("hasNeptuniaSkin").toBool()),midiPort,difference/24000);
}
