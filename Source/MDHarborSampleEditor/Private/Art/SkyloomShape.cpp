/** @file Deterministic, vertex-painted geometry for the playable sample. */
#include "Art/SkyloomShape.h"

#include "StaticMeshAttributes.h"

namespace Skyloom
{
	/** The asset builder packs linear source colors into the standard 8-bit vertex stream. */
	static FVector4f VertexColor(uint32 RGB)
	{
		const FColor ByteColor(uint8(RGB >> 16), uint8(RGB >> 8), uint8(RGB), 255);
		const FLinearColor Color = FLinearColor::FromSRGBColor(ByteColor);
		return FVector4f(Color.R, Color.G, Color.B, 1.f);
	}

	/** Register the attributes consumed by the UE static mesh builder. */
	FShape::FShape()
	{
		FStaticMeshAttributes Attributes(Mesh);
		Attributes.Register();
		Attributes.GetVertexInstanceUVs().SetNumChannels(1);
		Surface = Mesh.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Surface] = TEXT("Pigment");
	}

	/** Flat color is the most common case for an illustration made of cut facets. */
	void FShape::Tri(FVector A, FVector B, FVector C, uint32 RGB)
	{
		Gradient(A, B, C, RGB, RGB, RGB);
	}

	/** Build in object space, then reverse the index order for Unreal's front face. */
	void FShape::Gradient(FVector A, FVector B, FVector C, uint32 ColorA, uint32 ColorB, uint32 ColorC)
	{
		const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
		// A zero-radius end cap or an ellipsoid's poles can collapse one triangle.
		if (Normal.IsNearlyZero())
		{
			return;
		}
		const FVector Tangent = (B - A).GetSafeNormal();
		const FVector Across = FVector::CrossProduct(Normal, Tangent);
		FStaticMeshAttributes Attributes(Mesh);

		// Use independent corners to preserve sharp color boundaries and flat shading.
		const auto Corner = [&](FVector P, uint32 RGB)
		{
			const FVertexID Vertex = Mesh.CreateVertex();
			Attributes.GetVertexPositions()[Vertex] = FVector3f(P);
			const FVertexInstanceID Id = Mesh.CreateVertexInstance(Vertex);
			Attributes.GetVertexInstanceNormals()[Id] = FVector3f(Normal);
			Attributes.GetVertexInstanceTangents()[Id] = FVector3f(Tangent);
			Attributes.GetVertexInstanceBinormalSigns()[Id] = 1.f;
			Attributes.GetVertexInstanceColors()[Id] = VertexColor(RGB);
			const FVector Delta = P - A;
			Attributes.GetVertexInstanceUVs().Set(Id, 0, FVector2f(float(Delta | Tangent) * .01f, float(Delta | Across) * .01f));
			return Id;
		};
		const FVertexInstanceID Points[] = {Corner(A, ColorA), Corner(C, ColorC), Corner(B, ColorB)};
		Mesh.CreateTriangle(Surface, MakeArrayView(Points));
	}

	/** Two triangles preserve the color of a single panel. */
	void FShape::Quad(FVector A, FVector B, FVector C, FVector D, uint32 RGB)
	{
		Tri(A, B, C, RGB);
		Tri(A, C, D, RGB);
	}

	/** Construct opposing faces from three half-extents. */
	void FShape::Box(FVector Center, FVector Size, uint32 RGB, FRotator Rotation)
	{
		const FQuat Q = Rotation.Quaternion();
		const FVector X = Q.RotateVector({Size.X * .5, 0., 0.});
		const FVector Y = Q.RotateVector({0., Size.Y * .5, 0.});
		const FVector Z = Q.RotateVector({0., 0., Size.Z * .5});
		const auto Face = [&](FVector Offset, FVector U, FVector V)
		{
			const FVector P = Center + Offset;
			Quad(P-U-V, P+U-V, P+U+V, P-U+V, RGB);
		};
		Face(X, Y, Z); Face(-X, Z, Y);
		Face(Y, Z, X); Face(-Y, X, Z);
		Face(Z, X, Y); Face(-Z, Y, X);
	}

	/** Use a stable basis even for a rod parallel to the up vector. */
	void FShape::Rod(FVector Start, FVector End, double RadiusA, double RadiusB, uint32 RGB, int32 Sides, bool bCap)
	{
		const FVector W = (End - Start).GetSafeNormal();
		if (W.IsNearlyZero() || Sides < 3)
		{
			return;
		}
		FVector U, V;
		W.FindBestAxisVectors(U, V);
		V = W ^ U;
		const auto Unit = [&](int32 I)
		{
			const FVector P = Radial(360. * I / Sides, 1.);
			return U * P.X + V * P.Y;
		};
		for (int32 I = 0; I < Sides; ++I)
		{
			const FVector R = Unit(I);
			const FVector S = Unit(I + 1);
			const FVector A = Start + R * RadiusA;
			const FVector B = Start + S * RadiusA;
			const FVector C = End + S * RadiusB;
			const FVector D = End + R * RadiusB;
			Quad(A, B, C, D, RGB);
			if (bCap && RadiusA > 0.)
			{
				Tri(Start, B, A, RGB);
			}
			if (bCap && RadiusB > 0.)
			{
				Tri(End, D, C, RGB);
			}
		}
	}

	/** Vertical posts and platforms share the rod construction. */
	void FShape::Disc(FVector Base, double Radius, double Height, uint32 RGB, int32 Sides)
	{
		Rod(Base, Base + FVector(0., 0., Height), Radius, Radius, RGB, Sides);
	}

	/** Stagger alternating latitudes to keep the silhouettes organic. */
	void FShape::Oval(FVector Center, FVector Radii, uint32 RGB, int32 Sides, int32 Rows, FRotator Rotation)
	{
		const FQuat Q = Rotation.Quaternion();
		const auto At = [&](int32 I, int32 J)
		{
			const double Phi = UE_DOUBLE_PI * (double(J) / Rows - .5);
			const FVector P = Radial((I + .3 * (J % 2)) * 360. / Sides, FMath::Cos(Phi), FMath::Sin(Phi));
			return Center + Q.RotateVector(P * Radii);
		};
		for (int32 J = 0; J < Rows; ++J)
		{
			for (int32 I = 0; I < Sides; ++I)
			{
				Quad(At(I, J), At(I+1, J), At(I+1, J+1), At(I, J+1), RGB);
			}
		}
	}

	/** Close both ends of partial arcs so they remain solid from every view. */
	void FShape::Band(FVector Center, double Radius, double Width, double Height, uint32 RGB, int32 Sides,
		FRotator Rotation, double StartAngle, double Span)
	{
		const FQuat Q = Rotation.Quaternion();
		const auto At = [&](int32 I, double Edge, double Up)
		{
			return Center + Q.RotateVector(Radial(StartAngle + Span * I / Sides, Radius + Edge * Width * .5, Up * Height * .5));
		};
		for (int32 I = 0; I < Sides; ++I)
		{
			const FVector A = At(I, 1, -1), B = At(I+1, 1, -1), C = At(I+1, 1, 1), D = At(I, 1, 1);
			const FVector E = At(I, -1, -1), F = At(I+1, -1, -1), G = At(I+1, -1, 1), H = At(I, -1, 1);
			Quad(A, B, C, D, RGB);
			Quad(E, H, G, F, RGB);
			Quad(D, C, G, H, RGB);
			Quad(A, E, F, B, RGB);
			if (Span < 360. && I == 0)
			{
				Quad(A, D, H, E, RGB);
			}
			if (Span < 360. && I == Sides - 1)
			{
				Quad(B, F, G, C, RGB);
			}
		}
	}
}
