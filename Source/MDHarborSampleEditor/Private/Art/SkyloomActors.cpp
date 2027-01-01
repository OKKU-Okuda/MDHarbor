/** @file Original silhouettes and animated layers for Skyloom's interactive actors. */
#include "Art/SkyloomShape.h"
#include "Authoring/SkyloomCatalog.h"

namespace Skyloom
{
	using namespace Paint;

	/** A two-tone cut crystal with an octagonal waist. */
	static void Crystal(FShape& S, FVector P, double Radius, double HalfHeight, uint32 Light, uint32 Shade)
	{
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector A = P + Radial(45. * I, Radius);
			const FVector B = P + Radial(45. * (I + 1), Radius);
			S.Tri(A, B, P + FVector(0., 0., HalfHeight), I % 2 ? Shade : Light);
			S.Tri(B, A, P - FVector(0., 0., HalfHeight), I % 3 ? Shade : Light);
		}
	}

	/** The courier has a round ceramic head, split scarf and a brass spool on its back. */
	static bool MakeCourier(FCatalog& Catalog)
	{
		FShape Body, Light, Leaves, Jet, Pulse;
		const FRotator Upright(90, 0, 0);
		Body.Oval({0,0,-15}, {29,34,34}, Navy, 16, 8);
		Body.Oval({7,0,-14}, {27,32,30}, Honey, 14, 8);
		Body.Oval({3,0,35}, {40,44,34}, White, 18, 10);
		Body.Oval({16,0,34}, {32,42,27}, Petrol, 20, 10);
		Body.Oval({19,0,34}, {31,41,24}, Ink, 20, 10);
		Body.Oval({0,0,3}, {34,42,12}, Red, 16, 5);
		Body.Oval({-1,0,8}, {36,42,9}, Coral, 16, 5);

		// One large seam and two vents make the helmet readable from behind.
		Body.Rod({-40,0,35}, {-36,0,35}, 15, 19, Canvas, 16);
		Body.Rod({-42,0,35}, {-40,0,35}, 12, 13, Navy, 16);
		Light.Band({-42.6,0,35}, 8, 2.1, 1.1, Mint, 16, Upright);
		Body.Rod({-26,0,-14}, {-35,0,-14}, 23, 20, Brass, 12);
		Body.Rod({-34,0,-14}, {-38,0,-14}, 18, 17, Ink, 12);
		Light.Band({-38,0,-14}, 12, 3, 1.4, Lemon, 12, Upright);
		Light.Oval({-38,0,-14}, {2,6,6}, Aqua, 10, 5);
		for (int32 Side : {-1, 1})
		{
			const double D = Side;
			Light.Oval({47,13*D,35}, {2.5,4,8.5}, Mint, 10, 6);
			Body.Rod({1,39*D,34}, {1,48*D,34}, 17, 16, Brass, 12);
			Body.Rod({1,48*D,34}, {1,52*D,34}, 14, 11, Honey, 12);
			Body.Oval({1,52*D,34}, {7,3,7}, Navy, 10, 6);
			Body.Rod({1,26*D,-7}, {0,42*D,-22}, 9, 13, Petrol, 10);
			Body.Oval({-4,43*D,-21}, {15,13,20}, White, 12, 7, FRotator(0,0,-14*D));
			Body.Oval({-4,45*D,-32}, {12,11,12}, Honey, 12, 6);
			Body.Oval({2,16*D,-45}, {15,13,16}, Petrol, 10, 6);
			Body.Oval({4,16*D,-52}, {18,14,11}, Ink, 12, 6);
			Body.Oval({6,16*D,-49}, {17,14,9}, Orange, 12, 6);
			Light.Oval({-4,16*D,-60}, {11,8,3}, Aqua, 10, 5);
			Jet.Rod({-4,16*D,-56}, {-113,16*D,-49}, 10, 0, Mint, 9);
			const FVector ScarfEnd(-85 - 15 * D, 21 + 14 * D, -12 + D * 14);
			Body.Rod({-23,19*D,6}, ScarfEnd, 9, 4.8, D > 0 ? Coral : Red, 5);
			Body.Oval(ScarfEnd, {9,5,2}, Peach, 7, 4);
		}

		// The entire sprout turns about the cap's vertical axis.
		Body.Disc({0,0,66}, 10, 5, Brass, 14);
		Leaves.Disc({0,0,68}, 3.5, 16, Pine, 7);
		Leaves.Oval({2,17,86}, {12,23,5}, Lime, 10, 4, FRotator(0,0,-20));
		Leaves.Oval({-4,-14,86}, {10,20,5}, Turquoise, 10, 4, FRotator(0,0,22));
		Leaves.Oval({0,0,82}, {5,5,5}, Honey, 9, 4);

		// The action renderer scales this ring in XY only, from a base radius of one meter.
		Pulse.Band({0,0,0}, 99, 2, 4, Aqua, 72);
		for (int32 I = 0; I < 12; ++I)
		{
			Pulse.Band({0,0,4}, 95, 2, 3, Mint, 5, FRotator::ZeroRotator, I * 30., 18.);
			Pulse.Rod(Radial(I * 30., 96., 0.), Radial(I * 30., 96., 39.), 1.2, .12, Lemon, 5);
		}
		return Catalog.Bake(TEXT("SM_Courier"), Body)
			&& Catalog.Bake(TEXT("SM_CourierLamps"), Light, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_SeedRotor"), Leaves)
			&& Catalog.Bake(TEXT("SM_Jet"), Jet, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_SignalWave"), Pulse, EFinish::Glow);
	}

	/** A flower-shaped aerial with separate idle and online glyphs. */
	static bool MakeBeacon(FCatalog& Catalog)
	{
		FShape Post, Dormant, Awake, Sat;
		Post.Disc({0,0,0}, 93, 13, Navy);
		Post.Disc({0,0,12}, 82, 9, Brass);
		Post.Disc({0,0,21}, 66, 8, Cream);
		Post.Rod({0,0,26}, {0,0,96}, 45, 25, Petrol, 12);
		Post.Rod({0,0,89}, {0,0,119}, 25, 46, Honey, 12);
		Post.Disc({0,0,116}, 44, 9, Navy, 16);
		Post.Band({0,0,155}, 56, 5, 9, Honey, 24, FRotator(90,0,0));
		Post.Band({0,0,155}, 56, 5, 9, Brass, 24, FRotator(0,0,90));
		for (int32 I = 0; I < 6; ++I)
		{
			const double Angle = I * 60.;
			Post.Rod(Radial(Angle, 54, 27), Radial(Angle, 33, 91), 9, 5, White, 5);
			Post.Oval(Radial(Angle, 47, 106), {32,14,10}, I%2 ? Orange : Honey, 8, 5, FRotator(48,Angle,0));
			Sat.Band({0,0,37}, 121, 5, 4, Cream, 6, FRotator::ZeroRotator, Angle, 20.);
			Dormant.Band({0,0,13}, 84, 5, 5, Peach, 5, FRotator::ZeroRotator, Angle, 32.);
			Awake.Band({0,0,13}, 84, 5, 5, Aqua, 8, FRotator::ZeroRotator, Angle, 56.);
		}
		Crystal(Dormant, {0,0,168}, 25, 40, Lemon, Orange);
		Crystal(Awake, {0,0,168}, 34, 48, Aqua, Turquoise);
		Awake.Rod({0,0,178}, {0,0,535}, 5.5, 1.3, Mint, 8);
		Awake.Band({0,0,235}, 29, 4, 3, Mint, 20);
		Awake.Band({0,0,258}, 14, 3, 3, Aqua, 20);
		return Catalog.Bake(TEXT("SM_LotusPost"), Post)
			&& Catalog.Bake(TEXT("SM_LotusIdle"), Dormant, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_LotusLit"), Awake, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_Orbit"), Sat);
	}

	/** A compact scarlet beetle with retractable energy spines. */
	static bool MakeSentinel(FCatalog& Catalog)
	{
		FShape Shell, Alert, Rest;
		Shell.Oval({0,0,83}, {46,45,41}, Ink, 12, 8);
		Shell.Oval({-6,0,97}, {46,51,37}, Red, 12, 7);
		Shell.Oval({16,0,91}, {36,47,24}, Navy, 12, 6);
		Shell.Rod({0,0,43}, {0,0,58}, 19, 32, Petrol, 10);
		Shell.Disc({0,0,41}, 21, 7, Brass, 10);
		Shell.Band({0,0,56}, 40, 5, 7, Orange, 18);
		for (int32 Side : {-1, 1})
		{
			const double D = Side;
			Shell.Oval({-9,D*43,87}, {31,17,34}, Coral, 9, 5, FRotator(25,0,20*D));
			Shell.Rod({-8,D*30,109}, {7,D*48,150}, 8, 2, Ink, 6);
			Shell.Oval({7,D*48,150}, {6,6,6}, Peach, 8, 4);
			Alert.Box({49,D*14,90}, {6,22,6}, Peach, FRotator(0,-D*17,-D*21));
			Rest.Box({49,D*14,84}, {5,18,4}, Aqua, FRotator(0,-D*17,0));
		}
		for (int32 I = 0; I < 8; ++I)
		{
			const double Angle = I * 45.;
			Alert.Rod(Radial(Angle, 33, 66), Radial(Angle, 72, 44), 7, 0, Coral, 5);
			Alert.Band({0,0,6}, 87, 5, 3, Red, 5, FRotator::ZeroRotator, Angle, 29.);
		}
		Rest.Band({0,0,158}, 43, 5, 4, Mint, 18);
		Rest.Band({0,0,170}, 25, 3, 3, Aqua, 18);
		return Catalog.Bake(TEXT("SM_Sentry"), Shell)
			&& Catalog.Bake(TEXT("SM_SentryThreat"), Alert, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_SentryRest"), Rest, EFinish::Glow);
	}

	/** The destination is visible from spawn through the open center of the course. */
	static bool MakeGate(FCatalog& Catalog)
	{
		FShape Frame, Lock, Open;
		const FRotator Upright(90,0,0);
		const FVector Center(0,0,166);
		Frame.Band(Center, 205, 40, 69, Petrol, 48, Upright);
		Frame.Band(Center, 232, 26, 47, Cream, 48, Upright);
		Frame.Band(Center, 184, 9, 75, Honey, 48, Upright);
		for (int32 Side : {-1, 1})
		{
			const double Y = 211. * Side;
			Frame.Disc({0,Y,0}, 67, 20, Navy, 8);
			Frame.Disc({0,Y,20}, 56, 13, Brass, 8);
			Frame.Rod({0,Y,33}, {0,Y,174}, 47, 38, White, 8);
			Frame.Disc({0,Y,174}, 48, 15, Honey, 8);
			Frame.Rod({0,Y,186}, {0,Y,265}, 41, 22, Canvas, 8);
			Frame.Disc({0,Y,261}, 29, 19, Navy, 8);
			Crystal(Frame, {0,Y,313}, 25, 41, Honey, Orange);
			Lock.Rod({0,151.*Side,35}, {0,-151.*Side,249}, 4.5, 4.5, Coral, 6);
			Open.Rod({0,Y,340}, {0,Y,570}, 6, 1, Mint, 8);
		}
		Crystal(Frame, {0,0,423}, 49, 68, Honey, Brass);
		for (int32 I = 0; I < 9; ++I)
		{
			const double A = -72. + I * 18.;
			Frame.Band(Center, 255, 23, 47, I % 2 ? Orange : Honey, 4, Upright, A - 4., 8.);
			Lock.Band(Center, 203, 9, 78, Red, 3, Upright, A - 3., 6.);
		}
		Open.Band(Center, 203, 9, 78, Mint, 42, Upright);
		Open.Band(Center, 163, 5, 10, Aqua, 42, Upright);
		Open.Band({0,0,9}, 155, 8, 5, Mint, 36);
		return Catalog.Bake(TEXT("SM_SunGate"), Frame)
			&& Catalog.Bake(TEXT("SM_GateLocked"), Lock, EFinish::Glow)
			&& Catalog.Bake(TEXT("SM_GateOpen"), Open, EFinish::Glow);
	}

	/** One fixed tower and a separate rotor keep the turning pivot visible in the Blueprint. */
	static bool MakeWindmill(FCatalog& Catalog)
	{
		FShape Tower, Rotor;
		Tower.Disc({0,0,0}, 137, 44, Petrol, 12);
		Tower.Rod({0,0,44}, {0,0,454}, 118, 65, Cream, 12);
		Tower.Disc({0,0,142}, 111, 12, Canvas, 12);
		Tower.Disc({0,0,345}, 92, 19, Timber, 12);
		Tower.Disc({0,0,450}, 93, 13, Navy, 12);
		Tower.Disc({0,0,463}, 79, 83, White, 12);
		Tower.Disc({0,0,539}, 104, 17, Clay, 12);
		Tower.Rod({0,0,556}, {0,0,679}, 105, 8, Coral, 12);
		Tower.Oval({0,0,680}, {15,15,18}, Honey, 10, 5);
		Tower.Rod({-54,0,506}, {-97,0,506}, 26, 24, Navy, 12);
		for (int32 I = 0; I < 6; ++I)
		{
			const double A = I * 60.;
			Tower.Box(Radial(A, 92, 246), {11,31,60}, Navy, FRotator(-7,A,0));
			Tower.Box(Radial(A, 98, 245), {6,4,60}, Honey, FRotator(-7,A,0));
			Tower.Box(Radial(A, 100, 222), {12,40,9}, Clay, FRotator(0,A,0));
		}

		for (int32 I = 0; I < 4; ++I)
		{
			const double A = I * 90. + 16.;
			const FRotator Spin(0,0,A);
			Rotor.Box(Spin.RotateVector({0,0,139}), {18,16,284}, Timber, Spin);
			Rotor.Box(Spin.RotateVector({0,32,170}), {10,56,188}, White, Spin);
			Rotor.Box(Spin.RotateVector({0,32,254}), {13,59,24}, Coral, Spin);
			Rotor.Box(Spin.RotateVector({0,32,233}), {12,57,8}, Honey, Spin);
			for (int32 J = 0; J < 4; ++J)
			{
				Rotor.Box(Spin.RotateVector({-6,29,84.+J*45.}), {6,60,4}, Canvas, Spin);
			}
		}
		Rotor.Rod({-21,0,0}, {15,0,0}, 43, 37, Brass, 12);
		Rotor.Rod({-35,0,0}, {-21,0,0}, 26, 35, Honey, 12);
		Rotor.Oval({-30,0,0}, {21,21,21}, Ink, 10, 6);
		return Catalog.Bake(TEXT("SM_Windmill"), Tower)
			&& Catalog.Bake(TEXT("SM_MillSails"), Rotor);
	}

	/** All layers are separate assets with production-friendly names and pivots. */
	bool BuildActors(FCatalog& Catalog)
	{
		return MakeCourier(Catalog) && MakeBeacon(Catalog) && MakeSentinel(Catalog)
			&& MakeGate(Catalog) && MakeWindmill(Catalog);
	}
}
