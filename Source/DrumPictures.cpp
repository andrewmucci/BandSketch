#include "DrumPictures.h"

namespace
{
    // Every picture is drawn on a sheet this big, then scaled to fit.
    constexpr float sheetWidth = 48.0f, sheetHeight = 40.0f, middle = 24.0f;

    const juce::Colour drumColour   { 0xfff0997b };
    const juce::Colour cymbalColour { 0xfff2c94c };
    const juce::Colour detailColour { 0xffeceef2 };
    const juce::Colour standColour  { 0xff80858f };

    void strokeLines (juce::Graphics& g, juce::Colour colour, float width, std::initializer_list<juce::Line<float>> lines)
    {
        juce::Path path;
        for (const auto& line : lines)
        {
            path.startNewSubPath (line.getStart());
            path.lineTo (line.getEnd());
        }
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawDrum (juce::Graphics& g, float width, float height) // seen from slightly above
    {
        const float left = middle - width / 2, right = middle + width / 2;
        const float top = 20.0f - height / 2, bottom = 20.0f + height / 2;
        juce::Path body;
        body.startNewSubPath (left, top);
        body.lineTo (left, bottom);
        body.cubicTo (left, bottom + 6.5f, right, bottom + 6.5f, right, bottom);
        body.lineTo (right, top);
        g.setColour (drumColour);
        g.strokePath (body, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (left - 1.0f, top - 6.0f, width + 2.0f, 12.0f);
    }

    void drawStand (juce::Graphics& g)
    {
        strokeLines (g, standColour, 2.0f, { { 24, 20, 24, 37 }, { 17, 38, 24, 32 }, { 24, 32, 31, 38 } });
    }

    void drawPlate (juce::Graphics& g, float y, float halfWidth, float halfHeight) // one cymbal, edge on
    {
        g.fillEllipse (middle - halfWidth, y - halfHeight, halfWidth * 2, halfHeight * 2);
    }

    void drawBell (juce::Graphics& g, float y, float halfWidth, float height) // the dome in a cymbal's middle
    {
        juce::Path dome;
        dome.startNewSubPath (middle - halfWidth, y);
        dome.quadraticTo (middle, y - height * 2, middle + halfWidth, y);
        dome.closeSubPath();
        g.fillPath (dome);
    }

    void drawCymbal (juce::Graphics& g, float halfWidth, float degrees)
    {
        drawStand (g);
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (degrees), middle, 19.0f));
        g.setColour (cymbalColour);
        drawPlate (g, 19.0f, halfWidth, 4.5f);
        drawBell (g, 17.0f, 6.0f, 5.0f);
    }

    void drawTwo (juce::Graphics& g) // the "2" badge on the second one of a pair
    {
        g.setColour (detailColour);
        g.fillEllipse (33.0f, 0.0f, 14.0f, 14.0f);
        g.setColour (juce::Colour (0xff1c1d21));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("2", juce::Rectangle<float> (33.0f, 0.0f, 14.0f, 14.0f), juce::Justification::centred, false);
    }

    void drawHitMarks (juce::Graphics& g)
    {
        strokeLines (g, detailColour, 2.0f, { { 7, 5, 11, 9 }, { 24, 2, 24, 6 }, { 41, 5, 37, 9 } });
    }

    void drawSheet (juce::Graphics& g, DrumPicture picture)
    {
        switch (picture)
        {
            case DrumPicture::none: break;

            case DrumPicture::kick:
            case DrumPicture::kick2:
                strokeLines (g, drumColour, 2.0f, { { 11, 30, 7, 38 }, { 37, 30, 41, 38 } });
                g.drawEllipse (8.0f, 3.0f, 32.0f, 32.0f, 3.0f);
                g.fillEllipse (18.0f, 13.0f, 12.0f, 12.0f);
                break;

            case DrumPicture::snare:
            case DrumPicture::snare2: // (the wires underneath are what make it a snare)
                drawDrum (g, 36.0f, 12.0f);
                strokeLines (g, detailColour, 1.5f, { { 11, 22, 11, 28 }, { 17.5f, 23, 17.5f, 30 }, { 24, 23, 24, 30 },
                                                      { 30.5f, 23, 30.5f, 30 }, { 37, 22, 37, 28 } });
                break;

            case DrumPicture::rimShot:
                drawDrum (g, 36.0f, 12.0f);
                strokeLines (g, detailColour, 3.0f, { { 3, 4, 38, 17 } }); // the stick, across the rim
                break;

            case DrumPicture::lowTom:    drawDrum (g, 34.0f, 24.0f); break;
            case DrumPicture::lowMidTom: drawDrum (g, 29.0f, 21.0f); break;
            case DrumPicture::midTom:    drawDrum (g, 24.0f, 18.0f); break;
            case DrumPicture::highTom:   drawDrum (g, 19.0f, 14.0f); break;

            case DrumPicture::closedHat:
                drawStand (g);
                g.setColour (cymbalColour);
                drawPlate (g, 14.5f, 20.0f, 3.2f);
                drawPlate (g, 21.5f, 20.0f, 3.2f);
                break;

            case DrumPicture::openHat:
            {
                strokeLines (g, standColour, 2.0f, { { 24, 8, 24, 24 } });
                drawStand (g);
                g.setColour (cymbalColour);
                drawPlate (g, 24.0f, 20.0f, 3.2f);
                g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (-9.0f), middle, 8.0f));
                drawPlate (g, 8.0f, 20.0f, 3.2f);
                break;
            }

            case DrumPicture::crash:
            case DrumPicture::crash2:
                drawCymbal (g, 18.0f, -14.0f);
                drawHitMarks (g);
                break;

            case DrumPicture::ride:
            case DrumPicture::ride2:
                drawCymbal (g, 23.0f, 0.0f);
                break;

            case DrumPicture::rideBell: // just the bell filled in: that's the part you hit
                drawStand (g);
                g.setColour (cymbalColour);
                g.drawEllipse (2.0f, 15.0f, 44.0f, 9.0f, 2.0f);
                drawBell (g, 18.0f, 8.0f, 6.5f);
                strokeLines (g, detailColour, 2.0f, { { 24, 1, 24, 5 }, { 13, 4, 15.5f, 8 }, { 35, 4, 32.5f, 8 } });
                break;

            case DrumPicture::china: // its edge curls up
            {
                drawStand (g);
                juce::Path plate;
                plate.startNewSubPath (3, 9);
                plate.lineTo (10, 19);
                plate.lineTo (38, 19);
                plate.lineTo (45, 9);
                g.setColour (cymbalColour);
                g.strokePath (plate, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                drawBell (g, 18.0f, 6.0f, 5.0f);
                break;
            }

            case DrumPicture::cowbell:
            {
                juce::Path bell;
                bell.startNewSubPath (18, 11);
                bell.lineTo (30, 11);
                bell.lineTo (37, 34);
                bell.lineTo (11, 34);
                bell.closeSubPath();
                g.setColour (cymbalColour);
                g.fillPath (bell);
                g.strokePath (bell, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.drawRoundedRectangle (20.0f, 4.0f, 8.0f, 8.0f, 2.0f, 2.0f);
                break;
            }

            case DrumPicture::clap: // two hands
            {
                const auto hand = [&g] (float degrees, float x)
                {
                    const juce::Graphics::ScopedSaveState state (g);
                    g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (degrees), middle, 38.0f).translated (x, 0.0f));
                    g.setColour (drumColour);
                    g.fillRoundedRectangle (17.0f, 21.0f, 14.0f, 15.0f, 4.0f);
                    for (int finger = 0; finger < 4; ++finger)
                        g.fillRoundedRectangle (17.0f + finger * 3.65f, finger == 0 || finger == 3 ? 12.0f : 10.0f, 3.0f, 15.0f, 1.5f);
                };
                hand (-14.0f, -9.0f);
                hand (14.0f, 9.0f);
                strokeLines (g, detailColour, 2.0f, { { 24, 1, 24, 6 }, { 17, 2, 19, 6 }, { 31, 2, 29, 6 } });
                break;
            }
        }

        if (picture == DrumPicture::kick2 || picture == DrumPicture::snare2 || picture == DrumPicture::crash2 || picture == DrumPicture::ride2)
            drawTwo (g);
    }
}

void drawDrumPicture (juce::Graphics& g, DrumPicture picture, juce::Rectangle<float> area)
{
    const float scale = juce::jmin (area.getWidth() / sheetWidth, area.getHeight() / sheetHeight);
    if (picture == DrumPicture::none || scale <= 0.0f)
        return;

    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (scale)
                        .translated (area.getCentreX() - sheetWidth * scale / 2, area.getCentreY() - sheetHeight * scale / 2));
    drawSheet (g, picture);
}
