/** @file Build Skyloom's islands, walkways, plants and backdrop without imported art. */
#include "Art/SkyloomShape.h"
#include "Authoring/SkyloomCatalog.h"

namespace Skyloom
{
	using namespace Paint;

	/** Form a tapered cliff from irregular columns. Its outward edges double as the walkable boundary. */
	static bool MakeIsland(FCatalog& Catalog)
	{
		FShape RockFace;
		FRandomStream Random(45211);
		constexpr int32 Segments = 32;
		TArray<FVector> Lip, Shelf, Base;
		for (int32 I = 0; I < Segments; ++I)
		{
			const double A = 360. * I / Segments;
			Lip.Add(Radial(A, 600., 0.));
			Shelf.Add(Radial(A, Random.FRandRange(520,609), -Random.FRandRange(99,183)));
			Base.Add(Radial(A - 5., Random.FRandRange(295,398), -Random.FRandRange(300,472)));
		}
		for (int32 I = 0; I < Segments; ++I)
		{
			const int32 J = (I+1) % Segments;
			const FVector Low = Lip[I] - FVector(0,0,31);
			const FVector NextLow = Lip[J] - FVector(0,0,31);
			RockFace.Gradient(FVector::ZeroVector, Lip[I], Lip[J], 0x97d379, Grass, Grass);
			RockFace.Quad(Low, NextLow, Lip[J], Lip[I], I % 4 ? Leaf : 0x4ab46f);
			RockFace.Quad(Shelf[I], Shelf[J], NextLow, Low, I % 3 ? 0x799591 : 0x8fa29a);
			RockFace.Quad(Base[I], Base[J], Shelf[J], Shelf[I], I % 4 ? 0x596d81 : 0x556775);
			RockFace.Tri({0,0,-564}, Base[J], Base[I], 0x3e526d);
		}
		return Catalog.Bake(TEXT("SM_FloatingGarden"), RockFace, EFinish::Sun, true);
	}

	/** A single rising surface under the planks keeps jumping and dashing predictable. */
	static bool MakeBridge(FCatalog& Catalog, bool bClimb)
	{
		FShape S;
		const double Lift = bClimb ? 120. : 0.;
		constexpr double Run = 370.;
		const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Lift, Run));
		const FRotator Ramp(Pitch,0,0);
		const double Slope = FMath::Sqrt(Lift * Lift + Run * Run);
		S.Box({Run*.5,0,-21.+Lift*.5}, {Slope,388,40}, Timber, Ramp);
		S.Box({489,0,-20.+Lift}, {240,388,38}, Cedar);
		for (int32 I = 0; I < 20; ++I)
		{
			const double X = I < 12 ? Run * (I + .5) / 12. : Run + 30.*(I - 11.5);
			const double Z = FMath::Min(1., X / Run) * Lift;
			const FRotator R = I < 12 ? Ramp : FRotator::ZeroRotator;
			const double Width = (I < 12 ? Slope/12. : 30.) - 1.5;
			S.Box({X,0,Z}, {Width,382,10}, I % 3 == 0 ? Canvas : 0xd89c61, R);
			for (double D : {-1.,1.})
			{
				S.Box({X,D*161.,Z+6}, {Width,11,3}, D>0 ? Cream : White, R);
				if (I % 5 == 2)
				{
					S.Disc({X,D*184.,Z-28}, 13, 83, Navy, 8);
					S.Disc({X,D*184.,Z+52}, 15, 13, Honey, 8);
					S.Oval({X,D*184.,Z+71}, {10,10,10}, White, 8, 4);
				}
			}
		}
		return Catalog.Bake(bClimb ? TEXT("SM_RiseWalk") : TEXT("SM_LevelWalk"), S, EFinish::Sun, true);
	}

	/** Inlaid stone, directional arrows and a landing compass identify safe ground. */
	static bool MakeWayfinding(FCatalog& Catalog)
	{
		FShape Hub, Stone, Chevron, Plinth, Flag, Lantern;
		Hub.Disc({0,0,-6}, 252, 9, 0x507e83, 32);
		Hub.Disc({0,0,3}, 198, 2, 0x72a399, 32);
		Hub.Band({0,0,4}, 253, 19, 4, Cream, 40);
		Hub.Band({0,0,5}, 211, 5, 2, Honey, 40);
		for (int32 I = 0; I < 16; ++I)
		{
			const double A = 22.5*I;
			Hub.Band({0,0,5}, 232, 11, 3, I%4 ? Canvas : Lemon, 3, FRotator::ZeroRotator, A - 4, 8);
			if ((I%2) == 0)
			{
				const FVector Left = Radial(A-28, 45, 7);
				const FVector Right = Radial(A+28, 45, 7);
				const FVector Tip = Radial(A, I%4 ? 96 : 174, 7);
				const FVector Center(0,0,7);
				Hub.Tri(Center, Left, Tip, I%4 ? Glacier : White);
				Hub.Tri(Center, Tip, Right, I%4 ? Petrol : Honey);
			}
		}
		Hub.Disc({0,0,7}, 30, 4, Navy, 12);
		Hub.Disc({0,0,11}, 22, 2, Mint, 12);
		Stone.Rod({0,0,-12}, {0,0,3}, 53, 50, 0xc3bc91, 7);
		Stone.Disc({0,0,3}, 50, 1, 0xe5d8ac, 7);
		for (double D : {-1.,1.})
		{
			Chevron.Box({0,D*24,4}, {25,66,5}, Navy, FRotator(0,D*30,0));
			Chevron.Box({0,D*24,7}, {15,59,4}, Lemon, FRotator(0,D*30,0));
		}
		Plinth.Disc({0,0,-5}, 186, 8, 0x529087, 20);
		Plinth.Band({0,0,4}, 172, 21, 3, White, 20);
		Plinth.Band({0,0,4}, 142, 5, 3, Honey, 20);
		for (int32 I = 0; I < 8; ++I)
		{
			Plinth.Box(Radial(45.*I, 153, 6), {15,14,3}, Navy, FRotator(0,45.*I,0));
		}

		// A split swallowtail flag is recognizable even when the texture budget is zero.
		Flag.Disc({0,0,0}, 30, 19, Navy, 8);
		Flag.Disc({0,0,18}, 6, 237, Timber, 8);
		Flag.Disc({0,0,195}, 8, 12, Honey, 8);
		Flag.Oval({0,0,254}, {13,13,16}, Honey, 9, 5);
		Flag.Box({0,29,199}, {7,55,74}, Coral);
		Flag.Box({0,16,199}, {9,6,74}, Lemon);
		Flag.Box({0,58,221}, {7,65,28}, Coral, FRotator(0,0,-10));
		Flag.Box({0,58,177}, {7,65,28}, Coral, FRotator(0,0,10));
		Flag.Box({0,40,199}, {10,22,22}, White, FRotator(0,0,45));
		Lantern.Disc({0,0,0}, 32, 19, Rock, 8);
		Lantern.Disc({0,0,19}, 23, 70, Petrol, 8);
		Lantern.Disc({0,0,85}, 31, 10, Brass, 8);
		Lantern.Disc({0,0,95}, 24, 40, Lemon, 8);
		Lantern.Disc({0,0,134}, 29, 7, Navy, 8);
		Lantern.Rod({0,0,140}, {0,0,173}, 38, 6, Coral, 8);
		return Catalog.Bake(TEXT("SM_Compass"), Hub)
			&& Catalog.Bake(TEXT("SM_Paver"), Stone)
			&& Catalog.Bake(TEXT("SM_Chevron"), Chevron)
			&& Catalog.Bake(TEXT("SM_Landing"), Plinth)
			&& Catalog.Bake(TEXT("SM_Flag"), Flag)
			&& Catalog.Bake(TEXT("SM_Lantern"), Lantern);
	}

	/** Place rounded, flat-colored crowns on a branching trunk. */
	static bool MakeTree(FCatalog& Catalog, bool bSpring)
	{
		FShape S;
		S.Rod({0,0,-15}, {-16,3,133}, 32, 20, Timber, 8);
		S.Rod({-16,3,130}, {-2,1,249}, 21, 7, Cedar, 8);
		const uint32 Crown[] = {bSpring ? 0xf68967u : 0x1f8973u, bSpring ? 0xffad64u : 0x31ad78u,
			bSpring ? 0xffc474u : 0x56c77bu, bSpring ? 0xffdc98u : 0x8cd67du};
		for (int32 I = 0; I < 6; ++I)
		{
			const double Angle = 60.*I;
			const FVector Joint = Radial(Angle, 83, 173.+(I%3)*18.);
			S.Rod({-13,0,104}, Joint, 13, 7, Timber, 6);
			S.Rod({0,0,42}, Radial(Angle, 53, 0), 13, 8, Timber, 6);
			S.Oval(Joint + FVector(0,0,52), {86,74,68}, Crown[I%2], 9, 5, FRotator(7,Angle,10));
		}
		S.Oval({6,-3,284}, {131,122,111}, Crown[2], 11, 7);
		S.Oval({-15,1,343}, {92,82,82}, Crown[3], 10, 5);
		return Catalog.Bake(bSpring ? TEXT("SM_ApricotTree") : TEXT("SM_MintTree"), S);
	}

	/** Small plants are combined into reusable clusters and then instanced in the map. */
	static bool MakeScatter(FCatalog& Catalog)
	{
		FShape Bush, Flowers, Tuft, Rocks, PineTree;
		FRandomStream Stream(3391);
		Bush.Oval({0,0,21}, {61,55,51}, Leaf, 8, 5);
		Bush.Oval({-26,-36,20}, {42,38,37}, 0x4fbc70, 8, 5);
		Bush.Oval({3,39,13}, {51,32,38}, 0x9cd95b, 9, 4);
		for (int32 I = 0; I < 5; ++I)
		{
			const FVector Stem = Radial(72.*I, I*5., 0.);
			const FVector Blossom = Stem + Radial(72.*I, 8., Stream.FRandRange(16,40));
			Flowers.Rod(Stem, Blossom, 2., 1., Pine, 4);
			Flowers.Oval(Blossom, {9,9,6}, I%3 ? White : Honey, 6, 3);
			Flowers.Oval(Blossom+FVector(0,0,4), {4,4,3}, I%3 ? Orange : Coral, 5, 3);
			Tuft.Rod(Stem, Blossom*1.2, 8., 0., I%3 ? Leaf : Lime, 4);
		}
		Rocks.Oval({0,0,17}, {78,68,64}, 0x789399, 8, 5, FRotator(15,30,17));
		Rocks.Oval({52,36,8}, {39,38,34}, Glacier, 7, 4);
		Rocks.Oval({-35,50,12}, {31,49,43}, Rock, 7, 4);
		PineTree.Disc({0,0,-4}, 17, 170, Timber, 8);
		PineTree.Rod({0,0,55}, {0,0,221}, 103, 18, 0x237567, 10);
		PineTree.Rod({0,0,130}, {0,0,292}, 85, 12, 0x25946c, 10);
		PineTree.Rod({0,0,215}, {0,0,382}, 62, 0, 0x56b976, 10);
		return Catalog.Bake(TEXT("SM_Bramble"), Bush)
			&& Catalog.Bake(TEXT("SM_Daisies"), Flowers)
			&& Catalog.Bake(TEXT("SM_Grass"), Tuft)
			&& Catalog.Bake(TEXT("SM_Rubble"), Rocks)
			&& Catalog.Bake(TEXT("SM_Cypress"), PineTree);
	}

	/** A deep atmosphere painted in bands of vertex color and a soft bank of sculpted clouds. */
	static bool MakeSky(FCatalog& Catalog)
	{
		FShape Sky, Cloud, Cascade, Dawn;
		constexpr double Thickness = 78000.;
		constexpr double Heights[] = {-65000, -27000, -11200, -4500, 2100, 10000, 30000, 80000, 120000};
		constexpr uint32 Colors[] = {0x528fad,0x75c5cf,0x9edee1,0xffead0,0xade7ec,0x86d6ec,0x509ecc,0x326aa9,0x486ab3};
		for (int32 I = 0; I < 32; ++I)
		{
			for (int32 J = 0; J+1 < UE_ARRAY_COUNT(Heights); ++J)
			{
				const FVector A = Radial(I*11.25, Thickness, Heights[J]);
				const FVector B = Radial((I+1)*11.25, Thickness, Heights[J]);
				const FVector C = Radial((I+1)*11.25, Thickness, Heights[J+1]);
				const FVector D = Radial(I*11.25, Thickness, Heights[J+1]);
				Sky.Gradient(A,D,C,Colors[J],Colors[J+1],Colors[J+1]);
				Sky.Gradient(A,C,B,Colors[J],Colors[J+1],Colors[J]);
			}
			Sky.Tri({0,0,-65000}, Radial(I*11.25,Thickness,-65000), Radial((I+1)*11.25,Thickness,-65000), Colors[0]);
			Sky.Tri({0,0,120000}, Radial((I+1)*11.25,Thickness,120000), Radial(I*11.25,Thickness,120000), Colors[8]);
		}

		Cloud.Oval({-180,0,-18}, {250,175,104}, 0xd4e9f3, 14, 7);
		Cloud.Oval({80,0,-10}, {420,216,124}, 0xd4edf7, 16, 8);
		Cloud.Oval({0,10,79}, {245,182,178}, 0xfff8e9, 12, 6);
		Cloud.Oval({220,-42,43}, {159,139,148}, 0xfaf5ea, 10, 6);
		Cloud.Oval({432,10,-13}, {179,137,73}, 0xf4f9f1, 11, 6);
		Dawn.Oval({0,0,0}, {620,620,620}, Lemon, 28, 16);

		// Thin water ribbons descend from a few overhanging coves into the mist.
		for (int32 I = -2; I <= 2; ++I)
		{
			const double X = I * 31.;
			const double Height = 940. - FMath::Abs(I)*125.;
			Cascade.Box({X,0,-Height*.5}, {34,64,Height}, (I%2) ? 0x5ed4d9 : 0x91e9e6);
			Cascade.Oval({X,0,1}, {25,47,11}, Aqua, 8, 4);
			Cascade.Rod({X,32,-Height*.2}, {X,32,-Height*.8}, 3, 5, 0xcdffff, 5);
		}
		return Catalog.Bake(TEXT("SM_PaintedSky"), Sky, EFinish::Sky)
			&& Catalog.Bake(TEXT("SM_Cumulus"), Cloud, EFinish::Sun)
			&& Catalog.Bake(TEXT("SM_Cascade"), Cascade, EFinish::Sky)
			&& Catalog.Bake(TEXT("SM_Daylight"), Dawn, EFinish::Glow);
	}

	/** Publish reusable scenery, never an opaque world-sized asset. */
	bool BuildGarden(FCatalog& Catalog)
	{
		return MakeIsland(Catalog) && MakeBridge(Catalog, false) && MakeBridge(Catalog, true)
			&& MakeWayfinding(Catalog) && MakeTree(Catalog, false) && MakeTree(Catalog, true)
			&& MakeScatter(Catalog) && MakeSky(Catalog);
	}
}
