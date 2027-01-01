/** @file Plan list operations in logical rows before an editor touches focus or history. */
#pragma once

#include "Markdown/MDHarborList.h"

namespace MDHarborList
{
	/** Marker changes and task checks affect selected rows. Structural edits include descendants. */
	enum class EEdit : uint8
	{
		Indent, Outdent, MoveUp, MoveDown, Duplicate, InsertBelow, ToggleChecks
	};

	/** Read-only summary of an inclusive row selection and the branches it covers. */
	struct MDHARBOR_API FEditPlan
	{
		int32 First = INDEX_NONE;          /**< First selected line in document order. */
		int32 Last = INDEX_NONE;           /**< Last explicitly selected line. */
		int32 End = INDEX_NONE;            /**< First line after the last selected branch. */
		int32 LastRoot = INDEX_NONE;       /**< Final selected sibling for insertion. */
		int32 Previous = INDEX_NONE;       /**< Previous sibling of First, if any. */
		int32 NextEnd = INDEX_NONE;        /**< Exclusive end of the following sibling. */
		int32 Depth = 0;                   /**< Depth shared by all roots in this selection. */
		int32 Tasks = 0;                   /**< Number of explicitly selected checkboxes. */
		bool bAllChecked = false;          /**< Toggle to incomplete when all selected tasks are complete. */
		TOptional<EType> CommonType;       /**< Unset for a selection with more than one marker style. */

		/** Inspect the selection once to populate every menu action. */
		static FEditPlan Inspect(const FBlock& List, int32 FirstLine, int32 LastLine);
		/** Test a command without copying or mutating the list. */
		bool Allows(EEdit Edit) const;
	};

	/** Revalidate the target, edit the model once and report how far the caret should move. */
	MDHARBOR_API bool ApplyEdit(FBlock& List, int32 First, int32 Last, EEdit Edit, int32& OutShift);

	/** Remember actual ordinal values before children move or a marker splits a numbered group. */
	void ExpandOrdinals(FBlock& List);
	/** Restore one start per sibling group and synchronize the block's leading marker. */
	void CollapseOrdinals(FBlock& List);
}
