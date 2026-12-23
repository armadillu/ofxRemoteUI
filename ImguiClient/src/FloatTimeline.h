#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

struct FloatTimeline {
	enum class Interpolation { Hold, Linear, Bezier };

	// Time is a nonnegative distance from the key. Value is a signed offset.
	struct Tangent {
		double time = 0;
		double value = 0;
	};

	struct Key {
		double time = 0;
		double value = 0;
		Interpolation interpolation = Interpolation::Linear;
		bool linked = true;
		Tangent incoming, outgoing;
	};

	struct Segment {
		Tangent outgoing, incoming;
	};

	static constexpr double timeSpacing = 0.000001;
	static constexpr double minimumDuration = 0.001;
	static constexpr double maximumDuration = 86400;
	static constexpr double maximumValue = std::numeric_limits<float>::max();
	static constexpr double maximumTangentValue = 2 * maximumValue;
	static constexpr std::size_t maximumKeys = 4096;

	double duration = 2;
	bool loop = false;
	std::vector<Key> keys;

	bool valid() const {
		if (!std::isfinite(duration) || duration < minimumDuration || duration > maximumDuration ||
			keys.empty() || keys.size() > maximumKeys) return false;
		const auto validTangent = [](const Tangent &tangent) {
			return std::isfinite(tangent.time) && tangent.time >= 0 && tangent.time <= maximumDuration &&
				std::isfinite(tangent.value) && std::abs(tangent.value) <= maximumTangentValue;
		};
		for (std::size_t i = 0; i < keys.size(); ++i) {
			const auto &key = keys[i];
			if (!std::isfinite(key.time) || key.time < 0 || key.time > duration ||
				(i && key.time - keys[i - 1].time < timeSpacing * .5) ||
				!std::isfinite(key.value) || std::abs(key.value) > maximumValue ||
				!validTangent(key.incoming) || !validTangent(key.outgoing) ||
				(key.interpolation == Interpolation::Bezier && key.linked && !aligned(key))) return false;
		}
		return true;
	}

	static bool aligned(const Key &key) {
		const double a = key.incoming.value * key.outgoing.time;
		const double b = -key.outgoing.value * key.incoming.time;
		if (key.incoming.time == 0 && key.outgoing.time == 0)
			return key.incoming.value * key.outgoing.value <= 0;
		return std::abs(a - b) <= std::max(std::abs(a), std::abs(b)) * 1e-9;
	}

	bool isBezierSegment(std::size_t left) const {
		const auto &a = keys[left], &b = keys[left + 1];
		return a.interpolation != Interpolation::Hold &&
			(a.interpolation == Interpolation::Bezier || b.interpolation == Interpolation::Bezier ||
				(b.interpolation == Interpolation::Hold && (b.incoming.time != 0 || b.incoming.value != 0)));
	}

	Segment segment(std::size_t left) const {
		const auto &a = keys[left], &b = keys[left + 1];
		const double span = b.time - a.time;
		const double delta = b.value - a.value;
		Segment handles{
			a.interpolation == Interpolation::Bezier ? a.outgoing : Tangent{span / 3, delta / 3},
			b.interpolation == Interpolation::Linear ||
				(b.interpolation == Interpolation::Hold && b.incoming.time == 0 && b.incoming.value == 0)
				? Tangent{span / 3, -delta / 3} : b.incoming};
		// Shorten handles along their tangent when neighboring keys move closer.
		const double total = handles.outgoing.time + handles.incoming.time;
		if (total > span) {
			const double scale = span / total;
			handles.outgoing = {handles.outgoing.time * scale, handles.outgoing.value * scale};
			handles.incoming = {handles.incoming.time * scale, handles.incoming.value * scale};
		}
		return handles;
	}

	void makeBezier(std::size_t index) {
		auto &key = keys[index];
		const auto &before = index ? keys[index - 1] : key;
		const auto &after = index + 1 < keys.size() ? keys[index + 1] : key;
		const double span = after.time - before.time;
		double slope = span > 0 ? (after.value - before.value) / span : 0;
		if (index && index + 1 < keys.size()) {
			const double incomingSlope = (key.value - before.value) / (key.time - before.time);
			const double outgoingSlope = (after.value - key.value) / (after.time - key.time);
			slope = incomingSlope * outgoingSlope <= 0 ? 0 :
				std::copysign(std::min(std::abs(incomingSlope), std::abs(outgoingSlope)), incomingSlope);
		}
		const double incomingTime = (index ? key.time - before.time : span) / 3;
		const double outgoingTime = (index + 1 < keys.size() ? after.time - key.time : span) / 3;
		key.interpolation = Interpolation::Bezier;
		key.incoming = {incomingTime, -slope * incomingTime};
		key.outgoing = {outgoingTime, slope * outgoingTime};
		key.linked = true;
	}

	void setTangent(std::size_t index, bool incoming, Tangent tangent) {
		auto &key = keys[index];
		auto &edited = incoming ? key.incoming : key.outgoing;
		auto &opposite = incoming ? key.outgoing : key.incoming;
		edited = tangent;
		if (!key.linked) return;

		const bool hasOpposite = incoming ? index + 1 < keys.size() : index > 0;
		const double span = hasOpposite ?
			std::abs(key.time - keys[incoming ? index + 1 : index - 1].time) : tangent.time;
		if (tangent.time == 0) {
			opposite = {0, -tangent.value};
			return;
		}
		const double slope = -tangent.value / tangent.time;
		const double preferredTime = opposite.time > 0 ? opposite.time : span / 3;
		const double maximumTime = slope == 0 ? span : std::min(span, maximumTangentValue / std::abs(slope));
		const double time = std::min(preferredTime, maximumTime);
		opposite = {time, slope * time};
	}

	double sample(double time) const {
		if (keys.empty()) return 0;
		const auto right = std::upper_bound(keys.begin(), keys.end(), time,
			[](double time, const Key &key) { return time < key.time; });
		if (right == keys.begin()) return keys.front().value;
		if (right == keys.end()) return keys.back().value;
		const auto &left = *(right - 1);
		if (time == left.time || left.interpolation == Interpolation::Hold) return left.value;
		const double span = right->time - left.time;
		const double position = (time - left.time) / span;
		const auto segmentIndex = static_cast<std::size_t>(right - keys.begin() - 1);
		if (!isBezierSegment(segmentIndex)) return std::lerp(left.value, right->value, position);
		const auto handles = segment(segmentIndex);

		// Solve x(u) = position so the editor and transport share time semantics.
		double low = 0, high = 1;
		for (int i = 0; i < 32; ++i) {
			const double middle = (low + high) * .5;
			if (cubic(0, handles.outgoing.time / span, 1 - handles.incoming.time / span, 1, middle) < position) low = middle;
			else high = middle;
		}
		return std::clamp(cubic(left.value, left.value + handles.outgoing.value,
			right->value + handles.incoming.value, right->value, (low + high) * .5), -maximumValue, maximumValue);
	}

private:
	static double cubic(double start, double control1, double control2, double end, double t) {
		const double a = std::lerp(start, control1, t);
		const double b = std::lerp(control1, control2, t);
		const double c = std::lerp(control2, end, t);
		return std::lerp(std::lerp(a, b, t), std::lerp(b, c, t), t);
	}
};
