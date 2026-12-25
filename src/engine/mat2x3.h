#pragma once
#include <math.h>
#include "types.h"
#include "vec2.h"

namespace engine
{
struct Mat2x3
{
	f32 m00 = 1.0f, m01 = 0.0f, m02 = 0.0f;
	f32 m10 = 0.0f, m11 = 1.0f, m12 = 0.0f;

	static Mat2x3 identity() { return Mat2x3(); }

	static Mat2x3 makeFromPRS(const Vec2& position, f32 angleDegrees, const Vec2& scale)
	{
		constexpr f32 degToRad = 0.01745329251994329577f;
		f32 angle = angleDegrees * degToRad;
		f32 c = cosf(angle);
		f32 s = sinf(angle);
		Mat2x3 m;

		m.m00 = c * scale.x;
		m.m01 = -s * scale.y;
		m.m02 = position.x;
		m.m10 = s * scale.x;
		m.m11 = c * scale.y;
		m.m12 = position.y;

		return m;
	}

	Vec2 transform(const Vec2& point) const
	{
		return Vec2(
			m00 * point.x + m01 * point.y + m02,
			m10 * point.x + m11 * point.y + m12);
	}

	Mat2x3 operator*(const Mat2x3& rhs) const
	{
		Mat2x3 m;

		m.m00 = m00 * rhs.m00 + m01 * rhs.m10;
		m.m01 = m00 * rhs.m01 + m01 * rhs.m11;
		m.m02 = m00 * rhs.m02 + m01 * rhs.m12 + m02;
		m.m10 = m10 * rhs.m00 + m11 * rhs.m10;
		m.m11 = m10 * rhs.m01 + m11 * rhs.m11;
		m.m12 = m10 * rhs.m02 + m11 * rhs.m12 + m12;

		return m;
	}

	Mat2x3 inverse() const
	{
		f32 det = m00 * m11 - m01 * m10;

		if (fabsf(det) < 0.000001f)
			return Mat2x3();

		f32 invDet = 1.0f / det;
		Mat2x3 m;

		m.m00 = m11 * invDet;
		m.m01 = -m01 * invDet;
		m.m10 = -m10 * invDet;
		m.m11 = m00 * invDet;
		m.m02 = -(m.m00 * m02 + m.m01 * m12);
		m.m12 = -(m.m10 * m02 + m.m11 * m12);

		return m;
	}
};
}
