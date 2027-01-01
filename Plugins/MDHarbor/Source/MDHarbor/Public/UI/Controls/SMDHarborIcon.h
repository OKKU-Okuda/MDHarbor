/** @file Theme-aware vector icons used by MDHarbor controls. */
#pragma once

#include "Widgets/SLeafWidget.h"

/** Each visible entry has a matching 16-unit vector in Resources/Icons. */
enum class EMDHarborIcon : uint8
{
	None, Book, Library, Document, Folder, Sheets, Template, Outline, Focus, Expand, Collapse,
	Back, Forward, Left, Right, Up, Down, Plus, Minus, Close, More, Check, Edit, Save, Undo, Redo,
	Refresh, Search, Filter, Tag, Asset, Link, History, Warning, Info, Compare, Find, Replace,
	Preview, Source, Split, Blocks, Bold, Italic, Strike, Heading, Quote, List, Checklist, Table,
	Image, Code, Insert, Trash, Copy, Download, Upload, FolderPlus, Pin, Clock, Dot,
	Paragraph, NumberedList, AlignLeft, AlignCenter, AlignRight,
	MergeCells, UnmergeCells, FillCells, InsertRow, InsertColumn,
	Type, Property, Function, Grip, Video, Cut, ResizeLeft, ResizeRight, Settings, NewWindow,
	Underline, Highlight, ClearFormat, FontSize, LineSpacing, Indent, Outdent, Move, TextColor, Swap,
	MoveTop, MoveBottom, BoxChecked, BoxEmpty, Anchor,
	Count
};

/** A non-interactive icon with a fixed footprint, even when the active glyph changes. */
class MDHARBOR_API SMDHarborIcon final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborIcon)
		: _Icon(EMDHarborIcon::None), _Size(16.f), _ColorAndOpacity(FSlateColor::UseForeground())
	{}
		/** Leading glyph, using the workspace icon set. */
		SLATE_ATTRIBUTE(EMDHarborIcon, Icon)
		/** Preferred square in logical layout units. */
		SLATE_ARGUMENT(float, Size)
		/** Ink resolved against the owner style. */
		SLATE_ATTRIBUTE(FSlateColor, ColorAndOpacity)
	SLATE_END_ARGS()

	/** Bind the glyph and its colour without allocating a texture or registering a tick. */
	void Construct(const FArguments& InArgs);

	/** Return the widget's desired size for the supplied layout scale. */
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	TAttribute<EMDHarborIcon> Icon; /**< Currently requested glyph. */
	TAttribute<FSlateColor> Tint; /**< Ink resolved when the icon is painted. */
	float Size = 16.f; /**< Fixed allocation independent of the glyph. */
};
