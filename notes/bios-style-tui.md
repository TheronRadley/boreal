# Boreal interface notes: BIOS-style TUI

## What is this style called?

A **text-based user interface** (**TUI**) presents information and controls
using text characters rather than graphical windows and icons.

Boreal uses a **VGA text-mode TUI**. A useful description of its visual style
is **BIOS-style TUI**, because it resembles classic BIOS setup screens. You
might also hear **DOS-style interface** or **console dashboard**.

The resemblance is visual: Boreal is an operating system, not a BIOS setup
utility. Many modern UEFI setup screens use graphical interfaces instead.

## Features of the style

- **Colored text and backgrounds**, including the familiar blue panels.
- **Boxes and borders** made with text-mode box-drawing characters.
- **Columns and panels** that group related actions and information.
- **Highlighted selections** that show which item has keyboard focus.
- **Keyboard navigation** instead of relying on a mouse.
- **Short labels, descriptions, and instructions** visible on screen.

## Design direction for Boreal

Keep the colorful, boxed, keyboard-driven look as the system grows. Prefer
organized dashboards and categorized panels when they make features easier to
find and understand. Show useful descriptions and examples rather than placing
many unexplained commands on one line.

For new screens, check:

- [ ] Related items are grouped into clear columns or panels.
- [ ] The selected item and keyboard focus are easy to see.
- [ ] Navigation and exit keys are visible.
- [ ] Commands have understandable descriptions or examples.
- [ ] Destructive actions are clearly identified and require deliberate action.
- [ ] Text remains readable within the 80-by-25 character screen.

## Examples already in Boreal

| Screen | How to open it | What it does |
| --- | --- | --- |
| Dashboard | Type `dashboard` | Shows actions in columns, details for the selected action, and system information. |
| Command reference | Type `help` | Groups commands by category and shows syntax, examples, and safety notes. |
| System monitor | Type `sysmon` | Shows memory, uptime, RAM-file usage, and a scrollable kernel log. |
| Storage manager | Type `storage` | Shows snapshot status, previews, a path-by-path change overview, and confirmed recovery or save/load actions. |
| File manager | Type `files` | Browses and manages RAM files in boxed panels. |
| Text editor | Type `vedit <file>` | Opens a full-screen, keyboard-driven editor. |

For the current controls and storage precautions, see the [shell and VGA guide](../docs/shell.md).

## My notes

_Add preferences, ideas, or examples here._
