#include "Style/LayoutTypes.h"

#include <algorithm>

namespace holo {
GridTrack::GridTrack(const Length& fixedLength)
    : unit(TrackUnit::Fixed),
      minLength(fixedLength),
      maxLength(fixedLength),
      fraction(0.0f) {
}

GridTrack fr(float weight) {
    GridTrack track;
    track.unit = TrackUnit::Fraction;
    track.fraction = std::max(0.0f, weight);
    return track;
}

GridTrack minmax(const Length& minimum, const GridTrack& maximum) {
    GridTrack track;
    track.unit = TrackUnit::MinMax;
    track.minLength = minimum;
    track.maxLength = maximum.maxLength;
    track.fraction = maximum.fraction;
    return track;
}

GridTrack minmax(const Length& minimum, const Length& maximum) {
    GridTrack track;
    track.unit = TrackUnit::MinMax;
    track.minLength = minimum;
    track.maxLength = maximum;
    track.fraction = 0.0f;
    return track;
}

GridTemplate repeat(int count, const GridTrack& track) {
    GridTemplate grid;
    const int safeCount = std::max(1, count);
    grid.tracks.assign(static_cast<size_t>(safeCount), track);
    return grid;
}

GridTemplate repeat(AutoFillTag, const GridTrack& track) {
    GridTemplate grid;
    grid.autoFill = true;
    grid.repeatedTrack = track;
    return grid;
}

GridTemplate repeat(AutoFitTag, const GridTrack& track) {
    GridTemplate grid;
    grid.autoFill = true;
    grid.autoFit = true;
    grid.repeatedTrack = track;
    return grid;
}

StyleCondition widthBelow(float pixels) {
    return StyleCondition{ConditionKind::WidthBelow, pixels, false};
}

StyleCondition widthAbove(float pixels) {
    return StyleCondition{ConditionKind::WidthAbove, pixels, false};
}

StyleCondition heightBelow(float pixels) {
    return StyleCondition{ConditionKind::HeightBelow, pixels, false};
}

StyleCondition heightAbove(float pixels) {
    return StyleCondition{ConditionKind::HeightAbove, pixels, false};
}

StyleCondition notWhen(const StyleCondition& condition) {
    StyleCondition inverted = condition;
    inverted.negated = !condition.negated;
    return inverted;
}
}
