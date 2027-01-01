/** @file Small modeling primitives for the faceted Skyloom art set. */
#pragma once

#include "CoreMinimal.h"
#include "MeshDescription.h"

namespace Skyloom
{
	/** RGB pigments in display space. Material shading converts them to linear light. */
	namespace Paint
	{
		constexpr uint32 Ink = 0x132942;
		constexpr uint32 Navy = 0x21405b;
		constexpr uint32 Petrol = 0x266575;
		constexpr uint32 Turquoise = 0x24b6b0;
		constexpr uint32 Mint = 0x54f7d2;
		constexpr uint32 Aqua = 0x9ffff0;
		constexpr uint32 Clay = 0xce6443;
		constexpr uint32 Red = 0xdd424e;
		constexpr uint32 Coral = 0xff6349;
		constexpr uint32 Peach = 0xffbb76;
		constexpr uint32 Orange = 0xf48e35;
		constexpr uint32 Brass = 0xc37a36;
		constexpr uint32 Honey = 0xffbc3e;
		constexpr uint32 Lemon = 0xffeb8d;
		constexpr uint32 White = 0xfff9e1;
		constexpr uint32 Cream = 0xf7e6bc;
		constexpr uint32 Canvas = 0xe8c796;
		constexpr uint32 Timber = 0x8c5646;
		constexpr uint32 Cedar = 0xb3794c;
		constexpr uint32 Rock = 0x657884;
		constexpr uint32 Glacier = 0x94bec3;
		constexpr uint32 Grass = 0x73c783;
		constexpr uint32 Lime = 0xc6e86d;
		constexpr uint32 Leaf = 0x3a9c73;
		constexpr uint32 Pine = 0x217768;
		constexpr uint32 Lavender = 0xb189ec;
	}

	/** Make a point in the XY plane from an angle in degrees. */
	inline FVector Radial(double Angle, double Radius, double Z = 0.)
	{
		const double Radians = FMath::DegreesToRadians(Angle);
		return FVector(FMath::Cos(Radians) * Radius, FMath::Sin(Radians) * Radius, Z);
	}

	/** Add vertices with explicit normals and UVs, producing ordinary editable static mesh assets. */
	class FShape
	{
	public:
		/** Start a new independently colored surface. */
		FShape();

		/** Write one triangle. Input order follows the right-hand rule. */
		void Tri(FVector A, FVector B, FVector C, uint32 RGB);

		/** Blend the three colors over an individual facet, used by the sky and cliffs. */
		void Gradient(FVector A, FVector B, FVector C, uint32 ColorA, uint32 ColorB, uint32 ColorC);

		/** Split a planar face across its diagonal. */
		void Quad(FVector A, FVector B, FVector C, FVector D, uint32 RGB);

		/** Add a centered rectangular prism. Size is the full length of each axis. */
		void Box(FVector Center, FVector Size, uint32 RGB, FRotator Rotation = FRotator::ZeroRotator);

		/** Taper a rod along an arbitrary axis. Set one radius to zero for a cone. */
		void Rod(FVector Start, FVector End, double RadiusA, double RadiusB, uint32 RGB, int32 Sides = 10, bool bCap = true);

		/** A capped vertical disc, specified by its lower surface and height. */
		void Disc(FVector Base, double Radius, double Height, uint32 RGB, int32 Sides = 24);

		/** A faceted ellipsoid, scaled and then rotated about its own center. */
		void Oval(FVector Center, FVector Radii, uint32 RGB, int32 Sides = 12, int32 Rows = 7, FRotator Rotation = FRotator::ZeroRotator);

		/** A complete or partial annulus with a rectangular cross section. */
		void Band(FVector Center, double Radius, double Width, double Height, uint32 RGB, int32 Sides = 40,
			FRotator Rotation = FRotator::ZeroRotator, double StartAngle = 0., double Span = 360.);

		/** Finish the source mesh before building a persistent engine asset. */
		const FMeshDescription& Source() const { return Mesh; }

	private:
		/** Keep construction topology and the one material group together. */
		FMeshDescription Mesh;
		FPolygonGroupID Surface;
	};
}
