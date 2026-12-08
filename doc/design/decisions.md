# Slipstream interface: decisions

What was decided for Slipstream's new interface, why, and what each choice costs. Each decision gives the question, the options considered, the choice, the reasons and the costs; where a decision replaced an earlier one, the old choice is kept as one line under "Before". The rules these decisions apply are in `principles.md` (rule numbers refer to it), and the 22 boards that draw them are in `mockups.html` (images in `boards/`; board numbers refer to that page). Version 4, 2026-11-23.

Every question is decided. The point that was left to settle with the maintainer, which bar style the bars start in, is settled: every bar, the top bar included, starts in Fit to content (decisions 1 and 2). Where a decision replaced an earlier choice, the earlier one is noted under Before.

Who owns what. The design owner decides these rules and the design of play. **Chat belongs to the maintainer**: decision 6 is guidance for the maintainer's version, not a spec. Everything else described here is built on the maintainer's new interface (#703): its RmlUi host, kit, command surface, new panels and status area.

## Contents

- [Why this design](#why-this-design)
- [Glossary](#glossary)
- [How the design got here](#how-the-design-got-here)
- [The boards](#the-boards)
- Decisions: [1. The top bar, the Menu and the status area](#1-the-top-bar-the-menu-and-the-status-area) with [1.1 The place field](#11-the-place-field), [2. Pins and pin bars](#2-pins-and-pin-bars), [3. Where panels live](#3-where-panels-live) with [3.1 The Inventory panel](#31-the-inventory-panel), [4. Notifications](#4-notifications), [5. Stand up and Stop flying](#5-stand-up-and-stop-flying), [6. Chat](#6-chat-the-maintainers-these-rules-as-guidance), [7. People, the person card and friends](#7-people-the-person-card-and-friends), [8. Settings](#8-settings) with [8.1 Where each classic Preferences tab went](#81-where-each-classic-preferences-tab-went) and [8.2 Settings kept outside Preferences](#82-settings-kept-outside-preferences-photo-studio-quick-preferences-and-presets), [9. Camera mode](#9-camera-mode) with [9.1 The file size after a shot](#91-the-file-size-after-a-shot), [9.2 Chat in camera mode](#92-chat-in-camera-mode), [9.3 Panels in camera mode](#93-panels-in-camera-mode) and [9.4 Lighting in the Photo Studio rail](#94-lighting-in-the-photo-studio-rail), [10. Workbenches](#10-workbenches-dense-tools-such-as-the-edit-window-draft), [11. Visual language](#11-visual-language), [12. Replacing classic windows](#12-replacing-classic-windows) with [12.1 Open classic on every new window](#121-open-classic-on-every-new-window), [13. Settled questions](#13-settled-questions); decisions of 2026-11-28: [14. The world menu](#14-the-world-menu), [15. The status area's popovers](#15-the-status-areas-popovers), [16. The default interface size](#16-the-default-interface-size), [17. Pin bars that grow into a grid](#17-pin-bars-that-grow-into-a-grid), [18. Slipstream's colours](#18-slipstreams-colours), [19. Nearby's readouts](#19-nearbys-readouts), [20. Name tags and speech bubbles](#20-name-tags-and-speech-bubbles), [21. Contacts and permissions](#21-contacts-and-permissions); the decision of 2026-11-29: [22. Outfits: the chooser and Edit outfit](#22-outfits-the-chooser-and-edit-outfit); decisions of 2026-11-29 and 2026-11-30: [23. The login screen](#23-the-login-screen), [24. Item windows](#24-item-windows); proposed 2026-11-30: [26. The window anatomy](#26-the-window-anatomy)
- [Engineering notes](#engineering-notes)

## Why this design

Read this first. It is the case for the design in half a page; the numbered decisions below give each choice with its options and its cost.

**The aim.** The world is what people came for. The interface helps them act in it, then steps out of the way. Second Life has more features than a screen can hold and people depend on all of them, so the aim is not fewer features but few things visible, everything reachable, nothing lost.

**Six ideas carry the whole design.** `principles.md` and the page of boards state the same six, in the same words.

1. **The world comes first.** At rest, only the top bar and the folded strip of the default pin bar are on screen. (rules 1.1, 2.1)
2. **Everything has two doors.** Browse the Menu or search with `Ctrl+K`, and classic is always one link away. (rules 1.2, 1.3, 1.7)
3. **The interface keeps still.** Nothing moves, leaves or takes focus on its own. (rules 2.6, 9.1, 9.8)
4. **One place for each thing.** It shows once, where you would look for it. (rules 8.1, 8.6, 9.2)
5. **One meaning for each sign.** A colour, a label and an icon each mean one thing. (rules 4.4, 6.5, 10.6)
6. **The layout belongs to the person.** Everything has a default home, and whatever they move stays moved. (rules 1.8, 2.3, 8.8)

**What these answer.**

- *The classic interface.* It ships 22 toolbar buttons by default, every feature brings its own window, and offers, chat and confirmations compete in one notification stack (decisions 2, 3, 4). Ideas 1 and 4 are the answer. Classic itself stays, unchanged, for anyone who prefers it (idea 2).
- *What testers said.* Lists "as compact as possible, because the whole point is the view": the 22 dp dense row (decision 11) and idea 1. "I want my different DMs nicely segregated", and conversations listed down the left: one Chat panel with a column of conversations, and messages to you counted on their own rows (decision 6). Contacts built into the conversations window, as in classic, in preference to opening People: Contacts is the column's first row (decision 6).
- *What the first in-game test taught.* The test ran on a combined build: the maintainer's interface with this design's first implementation merged in. Its lessons, one line each:
  - Borders never show the world (decision 11; all boards).
  - A script dialog can always be moved and closed (decision 4; board 2).
  - One chat window, never two (decision 6; board 7a).
  - A friend coming online is one line, in one place (decision 4; board 2).
  - Someone sitting can always stand up (decision 5; board 1).
  - The status area starts short (decision 1; board 1).
  - One icon set (decision 11; all boards).
  - A door opens what it names (decision 7, rule 8.9; board 9).

**What is kept from the first build, and why.** This design is drawn on the maintainer's new interface, not beside it. Most of what was built stands, because it already did the job:

- **The kit and its RmlUi host.** Every board uses its tokens and components. The design changes values (600 for strong text, the radii, 28 and 22 dp heights), not the system.
- **The command index and the command surface.** The Menu, search and Settings are all generated from the index. That is what makes idea 2 cheap: one list, three views, no hand-kept menu.
- **Panels built in the kit end to end,** frame and content, never classic windows recoloured (rule 11.7, decision 13).
- **The status area's parts.** They are the build's; the design chose only which show by default.
- **The place chip.** Kept as built, set into the top bar's left group, with Home and the favourites star after it as two bar buttons (round 3). What its click opens changed (decision 1.1).
- **The chat column of round pictures with status dots, and Nearby chat as an icon.** Boards 7a to 7c draw the rules onto that layout. Chat stays the maintainer's to design.
- **People as its own panel and Inventory's 22 dp rows.** Each is in the design because it was built and worked.
- **Camera mode,** as built and shipped. Board 11 is drawn from the built document, with what decisions 9.1 to 9.4 add to it: the size of a shot, a line of chat, panels and lighting.

Where the design differs from the build, the decision names the build's version under "Considered" or "Before" and gives the reason, and the costs of the choice are listed beside it. Nothing here is claimed to be free.

**How the parts fit.**

| Surface                                   | Ideas it follows | Decision | Board      |
| ----------------------------------------- | ---------------- | -------- | ---------- |
| Top bar, Menu, command surface            | 1, 2             | 1, 1.1   | 1, 1b, 1c, 3, 4 |
| Status area, the bell and the chat chip   | 1, 5             | 1, 4     | 1, 2, 7a   |
| Pins and pin bars                         | 1, 6             | 2        | 1, 1b, 5, 5b |
| Panels: placements, docking by drag       | 3, 6             | 3        | 6, 7c, 10  |
| Cards, script dialogs, notes              | 3, 4             | 4        | 2          |
| Stand up / Stop flying pill               | 1, 4             | 5        | 1          |
| Chat panel, Contacts and the stream       | 4, 5             | 6        | 7a, 7b, 7c |
| People and the person card                | 4, 5             | 7        | 8, 9       |
| Settings                                  | 2, 4             | 8        | 10, 10b, 10c, 10d |
| Camera mode                               | 1, 3, 5          | 9        | 11, 11b    |
| The Edit window (draft)                   | 2, 5             | 10       | 12         |
| Colour, type, surfaces and icons          | 1, 5             | 11       | 13, all    |

## Glossary

One name per thing, used in all three documents.

| Term                                   | Means                                                                                                                                                                        |
| -------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Classic interface                      | The existing interface with its windows, menu bar and toolbars. It stays, unchanged.                                                                                         |
| New interface                          | The interface these documents describe, built on RmlUi. One switch chooses between the two.                                                                                  |
| Kit                                    | The new interface's shared tokens (colours, sizes, radii, type) and components.                                                                                              |
| Play                                   | The ordinary state: walking, chatting, looking. A mode (camera mode) replaces it for a while.                                                                                |
| World view                             | The part of the window that shows the world.                                                                                                                                 |
| Top bar                                | The bar at the top of the window (or at the bottom, where the build allows it), in one of the three bar styles: its three groups as three pills (Fit to content, the default), a strip across the window (Full width), or each control on its own pill. Its place is fixed; it is not dragged. Nothing docked covers it. Not "the bar" or "main bar". |
| Place chip                             | The chip on the top bar that names where you are, followed by Home and the favourites star as two bar buttons. A click on it, or `Alt+L`, turns it into the place field.                              |
| Place field                            | The place chip while it is typed in: a text field in the chip's place, with a list of places under it (the favourites and three recent places, or ranked matches once something is typed). Board 1c, decision 1.1. |
| Favourites                             | The landmarks in the inventory's Favorites folder, in its order. The star on the place chip adds the place you are at and takes it out again. Every favourite is a landmark; not every landmark is a favourite. |
| Command field                          | The field at the centre of the top bar. In Fit to content it is the centre pill itself.                                                                                     |
| Command surface                        | The search-and-run list that the command field or `Ctrl+K` opens. `Ctrl+K` names only the key.                                                                               |
| Menu                                   | The menu behind the Menu button and `F10`: Settings first, then the classic menus, generated each time. The Menu button is the hamburger icon (≡) alone, always at the far left of the top bar; it says "Menu (F10)" on pointing. |
| Command index                          | The list of every command, window and setting from which the Menu, the command surface and Settings are generated.                                                           |
| Pin                                    | A command, menu or window the user (or the default layout) put on a bar. Only commands are "pinned".                                                                         |
| Pin bar                                | A bar of pins on the left, bottom or right edge: the bottom pin bar, a side pin bar. Every pin bar starts in the Fit to content bar style and collapsed, as its edge tab, and comes out while the tab is pointed at; a click on the tab keeps it open. A whole pin bar moves to another edge by a drag on its empty space or its grip, and merges into a pin bar already there. |
| Add slot                               | "+ Add" at the end of the bottom pin bar, "+" at the end of a side pin bar. It shows only while the pointer is on that bar, and it is not a pin.                             |
| Upload                                 | A default pin in the top bar's left group, after Map: an arrow over a tray and the word Upload. It opens the upload list.                                                    |
| Status area                            | The right end of the top bar: balance, presets, gestures, media, volume, frame rate, clock, and the chat chip and the bell while something waits. "Status bar" is only the name of the Menu item that configures it. |
| Bell                                   | The status area's notification button. It exists only while a card waits, counts every card waiting for an answer, and opens their list at the end of the card column.       |
| Chat chip                              | The status area's button for messages to you: a speech bubble and the number of conversations that wrote to you and are unread, plus the requests that wait. It exists only while something waits, beside the bell, and a click opens the Chat panel at the newest. |
| Panel                                  | The one large surface type (Chat, People, Inventory, Settings). "Window" is kept for classic windows and operating-system windows.                                           |
| Docked, floating, own window           | The three placements of a panel. Earlier drafts called docked "pinned", and had a fourth, pull-out, now done by a pin (see Open panel on pointing). |
| Docked                                 | Fixed in an edge or a corner, at the panel's own size, sized to what it holds and resized from its free edges and corner. Dragging a free edge to the screen edge stretches it to the full height or width of that edge; only a stretched panel takes space from the world view. Two panels docked at one spot share it as tabs. |
| Open panel on pointing                 | A switch per pin, off by default, in the pin's right-click menu. With it on, a rest on the pin slides its panel out beside the pin at its own size, and the panel goes when the pointer leaves; a click on the pin keeps it. |
| Auto-hide bars                         | The one preference for folding pin bars: a row of Settings, Interface and a switch in the Menu, on by default. On, every pin bar rests as its edge tab, peeks while pointed at, and stays out once it is kept open. Off, every bar is shown and none folds. It does not cover the top bar or docked panels. |
| Keep this bar open                     | What a click on a folded bar's tab does, and a row in a pin's right-click menu while Auto-hide bars is on. A bar that is kept open never folds by itself; its grip folds it again. |
| Snap preview                           | The lit outline of the spot a dragged panel will take, an edge or a corner, shown before the pointer lets go. Let go elsewhere and the panel floats. |
| Dense row                              | The 22 dp row of a long list (People, Contacts, Inventory), beside the ordinary 28 dp row.                                                                                   |
| Edge tab                               | The shape of a collapsed pin bar or docked panel: a short raised tab flush with the screen edge, 88 dp long and 12 dp deep, centred on where the bar or panel sits, with rounded corners toward the world and one grip mark in it, no icon and no name. Nothing else of the bar or panel shows. A rest on a bar's tab brings the bar out while Auto-hide bars is on, and a click keeps it; a click on a panel's tab brings the panel back. An open bar or panel shows no tab. Until 2026-11-23 it was the edge strip, as long as its bar or panel. |
| Grip                                   | What an open pin bar or docked panel is collapsed by: a pill 3 by 24 dp on its inner edge, inside its own shape, shown while the pointer is on it. A click on it folds the bar or panel to its edge tab; a drag on a pin bar's grip moves the bar to another edge. |
| Bar style                              | How a bar sits over the world, chosen for each bar, the top bar and each pin bar: Fit to content, the default for every bar, a slim rounded surface wrapping just its pins, centred on its edge (on the top bar, each of its three groups as a separate pill); Full width, a solid strip along the whole edge; No background, each button on its own small pill. "Bar style ›" is in the right-click menu of any pin or of a bar's empty space, with "Apply to all bars". |
| Bar background                         | The earlier name for what is now a bar style: the switch "Show this bar's background" became the choice between Full width and No background, with Fit to content between them. See Bar style. |
| Collapsed                              | A pin bar on any edge, or a panel docked in a side edge or corner, folded to its edge tab at the screen edge until clicked. Said of the Chat panel's column, it means pictures only (see Chat column). |
| Peek                                   | A collapsed pin bar opened for a moment by the pointer resting on its tab, over the world, and folded again when the pointer leaves. Only while Auto-hide bars is on, as it is by default.        |
| Chat panel                             | The one panel for conversations, Contacts and Nearby chat.                                                                                                                   |
| Chat column                            | The column down the left of the Chat panel: Contacts, Nearby chat, then the open chats. Collapsed (the default) it shows pictures and icons only, each row's name on pointing; expanded it shows names too. |
| Friend icon                            | A person with a tick, drawn right after a friend's name where people are listed or shown (not in the chat log or the stream), with the name in the friend colour (blue, decision 18), while the setting Mark friends with an icon is on (off by default; decision 7). It says "Friend" on pointing. |
| Stream                                 | Nearby chat shown as lines over the world, in play and in camera mode. One of them is a stream line.                                                                         |
| Chat line                              | In camera mode, the one field under the stream, "Message nearby". `T` opens it, `Enter` sends and closes it, `Esc` closes it. Decision 9.2, board 11b.                      |
| Lighting                               | The section of the Photo Studio rail, after Sky and time, with the controls of the classic Personal Lighting window: colours, brightness, the sun, the moon and the clouds. Decision 9.4, board 11. |
| Band                                   | In camera mode, the part of the frame a panel may float in: under the top row of buttons and above the value strip. The Photo Studio rail keeps to it too. Decision 9.3.     |
| Card                                   | A small raised surface with actions: a notification that needs an answer, or a person card.                                                                                  |
| Script dialog                          | A card raised by an object's script. It shares the top-right column with the other cards, in arrival order.                                                                  |
| Note                                   | A short line top-centre about the user's own action. Camera mode's note for a shot has a second line with the picture's size. It fades.                                      |
| Hint                                   | A row of keys and what they do, or one line that says where something is, shown for eight seconds when it first matters.                                                                                               |
| Pill                                   | A small rounded label for a state that is on, or the Stand up / Stop flying button.                                                                                          |
| Scrim                                  | The dimming layer over the world behind the command surface.                                                                                                                 |
| Board                                  | One of the mockup screens (1 to 13 and 14 to 19, with letters for a board's companions: 1b, 7a to 7c, 10b to 10f and so on), or one of the boards that are not screens: board 1c, which shows the place field in three steps, board 5b, which explains collapse at twice the size, board 11b, which shows six crops of the camera view, and boards 14 and 16 to 17b, which show menus and crops side by side. |
| Requests                               | The notifications from a person that ask for an answer: a friendship, teleport or inventory offer, a group invitation. They live in the Chat panel, as cards behind the Requests row of its column, and are counted on the chat chip. A permission question or anything else an object asks, a group notice and a script dialog are cards top right. |
| Section (of Settings)                  | One of the twelve rows of the root of Settings: an icon, a name and a chevron. A click opens its section page. |
| Section page                           | What a section row opens, one level in: the section's common settings, seven at most, on cards, and a last row, Advanced. Laid out by hand. |
| Advanced page                          | What the Advanced row opens, two levels in: the rest of the section, on cards under the classic sub-tabs and headings. Where that is more than about 30 rows, it lists the groups as rows. Generated. |
| Group page                             | What a group row of a long Advanced page opens, three levels in and the deepest: one classic sub-tab, its headings as cards. Graphics has eight. |
| Card (of Settings)                     | A rounded group of rows, 10 dp inside the panel, with an optional small heading above it and an optional footnote under it. Elsewhere a card is a notification card or the person card. |
| Footnote                               | One or two lines in the caption size under a card of Settings, saying in plain words what its settings do or cost. |
| Action row                             | A row of Settings that is a classic button: it runs something or opens a window with its own job. One that destroys is alone on its card, in the bad colour. |
| Home (of a setting)                    | The one surface that owns a setting. Another surface may show it, as the same component, and names the home.                                                                 |
| The first build                        | The maintainer's first version of the new interface (#703), made before it was compared with the design.                                                                     |
| The first in-game test                 | The first session with the new interface running in the viewer, 2026-11-22, on a combined build: the maintainer's interface with this design's first implementation merged in.                                                                                                  |

## How the design got here

- Two early drafts (2026-11) had a search-only interface with fixed places for everything. They were withdrawn: nothing could be browsed, and a fixed layout is the first thing people fight.
- The third draft (2026-11-17) added the Menu beside search, four placements, cards and menus behind names, and objects that speak. A second pass on chat followed (2026-11-20).
- The build (#703, 2026-11-21): the maintainer's new interface, then the third draft applied on top of it where the two differed.
- The first in-game test (2026-11-22) led to this version: a shorter status area, surfaces that are opaque enough to read, the Stand up pill, movable script dialogs, one Chat panel, Contacts in the Chat panel, People opening on Nearby, and one icon set.
- The same day the design owner settled the questions this version had left and made further decisions: every pin bar collapses (with a Menu switch for all of them and an opt-in peek), the frame rate shows by default, Upload is an icon at the top right, Settings moves into the Menu, the collapse handle and the collapsed state are one edge strip, cards and script dialogs keep still in arrival order, and board 11 follows the built camera mode. They are folded into the decisions below.
- Then the owner's follow-ups: a friend is marked by an icon and a colour wherever the name shows (narrowed the same day to where people are listed or shown, not the chat log or the stream), and friends come first in Nearby (decisions 7, 11); the chat column is collapsed by default (decision 6); board 8 draws the person menu as an inset; and the note after a shot sits level with camera mode's top row (engineering notes).
- After them, the owner's further follow-ups: Inventory gets back the built views (All, Recent, Worn) and keeps its classic link in its menu (decision 3.1); a pull-out tab shows its panel's icon, so it cannot be taken for an edge strip (decision 3); and the top bar gets a background switch like the pin bars', for the maintainer, who prefers screen space to full-width strips (decision 1, board 1b).
- Then the owner's decisions on the bars: the background switch becomes a bar style for each bar, Full width, Fit to content or No background, with Apply to all bars (decisions 1 and 2, board 1b); and a whole pin bar moves by a drag on its empty space or its edge strip, merging into a pin bar already on the edge it is dropped on, while the top bar keeps its place (decision 2, board 5).
- Then the owner's decision on side pin bars: a side pin bar starts in Fit to content, its pins wrapped in one surface centred on the edge, because a full-height strip takes world for a few icons (decision 2, boards 5, 5b and 6).
- Then the owner's decisions after the maintainer's review of board 6, which found the full-height side panels a waste of room and asked for docking by putting a window where it should go: a docked panel sits at its own size in an edge or a corner and can be stretched to full height, two at one spot are tabs, docking is done by dragging with a snap preview, and a pull-out is a small window from its tab (decision 3, boards 6, 7c and 10); every bar starts in Fit to content and a new account's bottom pin bar is on screen (decisions 1 and 2, every board); Chat leaves the top bar for a chat chip in the status area; Upload joins Map in the top bar's left group, with its word; and the Menu button is the hamburger icon alone (decision 1).
- Then the owner's decision that a new panel ships only when it does the whole job, and that someone who wants classic switches the whole interface. Settings lost its "Show in Preferences" rows and took in everything classic Preferences has: twelve sections, a face and a generated page for each, and three kinds of row (decisions 8 and 8.1; boards 10, 10b and 10c). The settings that classic also keeps in Photo Studio and Quick Preferences each got one owner (decision 8.2).
- Then the owner's review of that Settings: everything was in it, and it read as classic Preferences rearranged, not made easy. It was redrawn on the model of a phone's settings: a plain list of sections, a page of cards for each with the common settings first and one Advanced row for the rest, actions as rows of their own, a flat search, and one count where there had been dozens (decision 8; boards 10, 10b and 10c). In the same pass an open docked panel lost the strip that was drawn beside it and got a small grip inside its own shape (decision 3).
- Then the owner folded pull-out into pins. A pull-out tab and a pin showed the same icon, and one opened on pointing and the other on a click, so the placement went and a pin got a switch, Open panel on pointing (decisions 2 and 3; boards 1b and 6). In the same pass Settings got its eighth Graphics group, Rez effects, and board 10d lost its inset for three steps side by side (decision 8).
- Then three decisions on the boards that followed: keep it open left the panel header, since a docked panel stays until it is closed; board 5 lost its inset; and a value with a range became a slider in its row wherever people tune it by feel, with a stepper kept for exact amounts (decisions 3 and 8).
- On 2026-11-23 the design owner decided how people go to a place. The build's place chip opened a long teleport history; three options were drawn, and the owner chose the one where the chip itself becomes the field (decision 1.1, board 1c).
- On 2026-11-23 the owner, after talking with the maintainer, turned a default round: a pin bar starts collapsed, as its strip, and comes out while the strip is pointed at, so that the world has the whole screen until the pins are wanted (decision 2; boards 1 and 5b).
- The same day the maintainer proposed one preference in place of a switch on every bar, and the owner took it: Auto-hide bars, on by default, in Settings and in the Menu, where Hide pin bars was (decision 2; boards 1b, 3 and 5b).
- Then the owner found the folded strip on board 1 too big, since it ran the whole length of the bar. The folded state became a short tab, the length the maintainer's build gives its folded tool grid, for every bar and for a docked panel; the open bar is unchanged (decisions 2 and 3; boards 1, 5 and 5b).
- The same day a photographer's feedback on camera mode was answered. They adjust for a long time before a shot and could not read chat, talk, open Inventory or see how large a saved picture was. Options were drawn, and the owner chose: the note and the review card give a shot's size, with a limit the person sets; nearby chat shows as the stream and `T` opens one line; and Inventory opens from camera mode's own Menu and floats in the rail's band (decisions 9.1 to 9.3; boards 11 and 11b). In a follow-up the owner gave Photo Studio one door each, its chip for the rail and the rail's last row for the full window, and asked for personal lighting in camera mode: a Lighting section in the rail (decision 9.4; board 11).
- On 2026-11-28 the design owner decided five questions raised by the maintainer's review of the build: a kit menu for a right-click in the world, with the classic pie kept for those who chose it (decision 14); Automatic as the default interface size (decision 16); a side pin bar that grows into a grid, not one central bar (decision 17; on 2026-11-29 the bottom pin bar too: names while they fit, then up to three rows); the logo's purple as the accent and its blue for friends, with the frame rate's top band in a blue of its own (decision 18); and Nearby grouped by place, with marks after the name (decision 19). On 2026-11-29 the owner chose the volume popover with sliders only, its switches left in Settings (decision 15). In the same pass Home and the favourites star became two bar buttons after the place chip (decision 1).

## The boards

| Board | Shows                                                                     | Decisions |
| ----- | ------------------------------------------------------------------------- | --------- |
| 1     | Play at rest                                                              | 1, 2, 5   |
| 1b    | Bar styles: Full width and No background, and the Bar style menu          | 1, 2      |
| 1c    | Going to a place: the place field clicked, typed in, and with a SLURL pasted (explanatory) | 1, 1.1    |
| 2     | Notifications, with the chat chip                                         | 1, 4      |
| 3     | The Menu (`F10`), Settings first                                          | 1, 2, 8   |
| 4     | The command surface (`Ctrl+K`)                                            | 1, 11     |
| 5     | Pin bars: a drag, and one bar collapsed                                   | 2         |
| 5b    | A pin bar: folded by default, peeking, kept open, its grip (explanatory)   | 2, 3      |
| 6     | Where panels live: docking by drag, own size, tabs, floating              | 3, 3.1, 11 |
| 7a    | Chat, collapsed (the default): pictures, names on pointing (guidance)     | 6, 7, 11  |
| 7b    | Chat, expanded: the column of pictures and names (guidance)               | 2, 6, 7   |
| 7c    | Contacts in the Chat panel, docked at its own size (guidance)             | 3, 6, 7, 11 |
| 8     | The person card, and its menu as an inset                                 | 7         |
| 9     | People, Nearby by distance, with a friend's card                          | 7, 11     |
| 10    | Settings, the root: a search field, twelve sections on cards, Changed settings | 1, 3, 8, 8.1 |
| 10b   | Settings: the Graphics page, values changed in their rows, the reset arrow | 8, 8.1, 8.2 |
| 10c   | Settings: a search, a flat list where each result says its place          | 8, 8.1    |
| 10d   | Settings in three steps: Graphics, its Advanced page, one group's page    | 8, 8.1    |
| 11    | Camera mode, with Photo Studio's Lighting section, the note after a shot and the stream | 9, 9.1, 9.2, 9.4 |
| 11b   | Camera mode in six crops: the chat line, the Menu and Inventory, the file size (explanatory) | 9.1, 9.2, 9.3 |
| 12    | Build: the Texture tab (draft)                                            | 10        |
| 13    | Light theme and the upload list                                           | 1, 11     |
| 14    | The world menu: another person, an object, yourself, land                 | 7, 14     |
| 15    | The status area's popovers, and the volume option not chosen             | 1, 8.2, 15 |
| 16    | The default size on large screens: a 4K screen before and with Automatic  | 8, 16     |
| 17    | Pin bars that grow into a grid: three side crops, three bottom crops      | 2, 17     |
| 17b   | One central bar (not chosen)                                              | 1, 2, 17  |
| 18    | Slipstream's colours, on boards 9 and 7b                                  | 7, 11, 18 |
| 19    | Nearby, with its readouts                                                 | 7, 19     |
| 20    | Name tags: today and three styles, over bright, middle and dark ground  | 11, 18, 20 |
| 20b   | Speech bubbles in style B: a friend in conversation, a stranger, typing, a shout | 6, 20     |
| 21    | Contacts and permissions: marks on friends' rows, the card on a rest      | 6, 7, 21  |
| 23    | Login: the card, on first launch and for a returning person (renders of the build) | 23        |
| 23b   | Login: signing in, a two-factor code, grids (renders of the build)        | 23        |
| 23c   | Login: progress, an unknown certificate, the Terms of Service (renders of the build) | 23        |
| 23d   | Login: the Flow backdrop, Classic muted and still, the login Menu (renders of the build) | 23        |
| 24    | Item windows: an animation and a sound (renders of the build)             | 3, 12.1, 24 |
| 24b   | Item windows: a gesture (a render of the build)                           | 24        |
| 24c   | Item windows: a picture opened from chat (renders of the build)           | 24        |
| 25    | Groups: a group you're in, and one you're not (proposed)                  | 7         |
| 25b   | Groups: members and notices (proposed)                                    | 7         |

Board 5b is not a screen. It explains the edge tab with four views of the middle of the screen's left edge at twice the size (the second a collapsed bar peeking), and is numbered 5b so that the other boards keep their numbers. Board 1b is numbered the same way: it is board 1 with its top bar in Full width, its bottom pin bar in No background, and a left pin bar in the default, Fit to content. Boards 10b and 10c are numbered the same way too: they are Settings one level in and during a search. Board 10d, like board 5b, is not a screen: it shows three pages of Settings side by side. Board 11b is not a screen either: it shows six crops of the camera view. Board 1c is not a screen either: it shows the top left of the play view three times, as the three steps of the place field. Board 1 draws the default, the bottom pin bar folded to its tab. Every other board that shows the play view draws that default too. Boards 1b, 5, 5b and 7b draw the bar open, because they are about the bar or a pin.

Boards 23 to 24c are not drawn in the page's kit like the others: they are renders of the built windows, cut to the part that matters, and their pictures are in `boards/shots/`. Boards 25 and 25b are a mockup of a design that is proposed, not built. Board 22 is left for the outfits of decision 22, so that the boards keep the numbers of their decisions.

Decision 11 (visual language) applies to every board; the table names it where a board shows one of its points, as the captions do.

---

## 1. The top bar, the Menu and the status area

**Question.** What is always on screen in play, and how does someone reach the hundreds of things that are not?

**Considered.**

- **A. The classic eight buttons** (People, Chat, Inventory, Build, Map, Search, Snapshot, Settings). Familiar; half are not everyday, and the bar is lopsided.
- **B. Icons only.** Fits more; fails 4.1 and 4.7.
- **C. Search only** (the early drafts). Nothing can be browsed.
- **D. A hand-made More menu** of what left the bar (the first build). Something new to keep up, and still not everything.
- **E. A floating pill with the place and the field, status in its own pill** (the first build).
- **F. One top bar built round a centred field, with a generated Menu.**

**Chosen: F** (boards 1, 1b, 3, 4).

`[Menu] [place chip] [Home] [star] [Map] [Upload]  ·  [Search or run a command, Ctrl K]  ·  [status area]`

- **Two doors, equal in standing** (rules 1.2, 1.7). The Menu browses; the command field searches.
- **The Menu button is the hamburger icon alone** (≡), with no word (the design owner's decision, 2026-11-22). It is always at the far left of the top bar and says "Menu (F10)" on pointing. It is on rule 4.7's list of icon-only buttons.
  - *Considered.* The icon with the word Menu (until this decision). The icon alone.
  - **Chosen: the icon alone.** The maintainer's review asked for it, and an average user recognised the picture without knowing its name: the three lines are a universal symbol from phone apps, and the button never moves.
  - *Cost.* The word is gone for people who look for "Menu" by name; the tooltip and `F10` remain.
- **The Menu** (`F10`) is generated each time it opens from the classic menu bar. Its left column starts with Settings (a gear, the word, `Ctrl+P`), set apart by a line; then the classic top-level menus (Advanced, Develop and RLVa while they are shown); then Windows, Status bar and the Auto-hide bars switch (decision 2); then "Reset the layout" and "Use the classic interface". Its right column holds the open menu's live items with their keys, checks, greyed rows and submenus, in a second column when long. Classic labels are kept as they are; the menu files are not touched.
- **The command surface** (`Ctrl+K`) shows each result's kind and path, so search teaches browsing. Settings change in place with the arrow keys. `Shift+Enter`, or the Pin button on a row, pins the result to the top bar. It will find places too: landmarks, the favourites among them, become a kind in the command index, each with its folder as its path. The build's index does not hold them yet (engineering notes).
- **The place chip** turns into the place field on a click or `Alt+L`: a text field in its own place, with the favourites and three recent places under it (decision 1.1, board 1c). Home and the favourites star are two 22 dp bar buttons right after it (round 3; until then they were 20 dp buttons inside the chip); the star saves the place you are at in one click. About Land is the first row of the chip's right-click menu.
- **Map and Upload are pins** on the top bar, so they can be unpinned or moved like any pin, and like any pin each shows its icon and its word: a folded map for Map, an arrow over a tray for Upload (rule 10.6).
- **Chat is not on the top bar** (the design owner's decision, 2026-11-22). It opens from `Enter` (nearby chat), `Tab` (the newest chat to you), the Menu and `Ctrl+K`, and anyone can pin it to any bar. The count the Chat pin's badge carried, the conversations that wrote to you, moves to the chat chip in the status area (below).
  - *Considered.* Chat as a default pin with its badge (until this decision). Chat removed with nothing in its place, leaving messages to you counted only on the Chat panel's column. A chat chip in the status area that exists only while messages wait.
  - **Chosen: the chat chip.** A Chat button on the top bar all evening is a control most people reach by key, and the number on it is what mattered; the status area is where things that wait are counted, and the chip follows the bell's pattern, so it is learnt once.
  - *Cost.* Chat has no button at rest: a new user finds it from `Enter`, the Menu or `Ctrl+K`, or from the chip once someone writes. The chip sits on the right while the Chat panel opens bottom left, the one exception to rule 8.2.
- **Settings is the Menu's first row,** not a top bar button. It keeps `Ctrl+P` and its place in the command surface, and anyone who wants it on the top bar can pin it there like any Menu item.
- **Upload** is a default pin in the top bar's left group, after Map: a line arrow over a tray, from the boards' icon set, and the word (the design owner's decision, 2026-11-22). It opens the upload list under it (board 13): Image, Sound, Animation, Model, Material, Bulk upload, with Bulk upload last. Fees show as the build shows them, in the label where the classic menu has one (Sound and Animation, L$10 each); the others show theirs when the file is chosen. The list is the build's upload command (Build › Upload), which stays in the command surface; anyone who never uploads unpins it. Considered: an icon alone at the top right, just left of the status area (until this decision), on rule 4.7's list of icon-only buttons; and Upload in the Menu only.
- **Inventory and Snapshot are not on the top bar.** They are default pins on the bottom pin bar (decision 2); Snapshot keeps its key and its Menu item.
- **The status area shows a short set by default** (board 1): the chat chip and the bell (each only while something waits), the L$ balance with a chevron (Buy L$ and Shop behind it), camera presets, graphics presets, gestures, media, volume, the frame rate and the clock. The frame rate is small, its number always shown, coloured in four bands: blue from 60, green from 45, yellow from 25, red below (the maintainer's call of 2026-11-28: blue catches the eye and shows off a smooth frame rate). The blue is a token of its own, `best` (#6aafff dark, #1858b8 light, the blue the accent was before decision 18), not the accent, so it stays blue now that the accent is purple. The clock reads "8:42 PM SLT", follows the classic 12/24 h and seconds settings, and its tooltip names Second Life time. Parcel, ping and packet loss, and bandwidth are off by default and switch on in Menu, Status bar; ping and packet loss, when shown, use good / warn / bad (green, yellow, red). What the two preset buttons open, and who owns a preset, is in decision 8.2.
- **The chat chip** (the design owner's decision, 2026-11-22; boards 2, 7a to 7c, 8): a speech bubble and the number of conversations that wrote to you and are unread, plus the requests that wait in the Chat panel (decision 4), at the left of the status area, before the bell. It exists only while one waits (rule 2.10), says "Messages to you" with the count when pointed at, and a click opens the Chat panel at the newest of them. It counts conversations, not messages, as the Chat pin's badge did; the Chat panel's column still counts each conversation's messages on its row (decision 6). Group chatter never counts; a mention does.
- **The top bar has a bar style, like every pin bar** (the design owner's decision, 2026-11-22, after the maintainer's preference for screen space over full-width strips; board 1b). It replaces the background switch the top bar had for part of that day. The three styles:
  - *Fit to content,* the default: the three groups each wrap their content, as three separate pills in the raised surface, where they were; the command field is itself the centre pill, with no surface round it, so the field and the pill are one shape with one radius: the left group (the Menu, the place chip with Home and the star, the top bar pins), the command field on the centre line, and the right group (the status area).
  - *Full width:* the 28 dp bar across the window, with its bottom line.
  - *No background:* each control on its own small pill: the Menu, the place chip, each pin, the command field and the status area. The place chip and the status area stay one pill each, since each is one control made of parts, and a pill round every 22 dp status icon would be a row of beads.

  In Fit to content and No background the world view is not reserved behind the bar. The style is under "Bar style ›" in the right-click menu of any top bar pin or of the bar's empty space, with "Apply to all bars" (decision 2), and Menu, Status bar keeps a row for it, "Top bar style".
  - *Considered.* The full-width bar only (this design until the maintainer asked). The first build's floating pills only (option E). A background switch, on or off (the design for part of 2026-11-22). Three styles, set per bar. For Fit to content on the top bar: its three groups as three pills, or one wrap round all of them.
  - **Chosen: three styles per bar, Fit to content by default, wrapping the three groups as three pills.** Three pills and not one wrap because each group stays where it is in Full width, the Menu in the top-left corner and the status area in the top-right, so changing the style moves nothing and nothing is learnt again, and the world shows between them. One wrap would either run nearly the width of the window, which gains little over Full width, or pull the groups in from the corners towards the field, moving every control people know.
- **The top bar starts in Fit to content** (the design owner's decision, 2026-11-22, settling the point left open with the maintainer; every board).
  - *Question.* Which bar style does the top bar start in?
  - *A. Full width* (until this decision): a 28 dp strip that marks the top edge and reads over any world.
  - *B. Fit to content:* its three groups as three pills, where they were, with the world between them.
  - *C. No background:* each control on its own pill; the most edges, and the hardest to read (rule 10.2).
  - **Chosen: B.** It is what every other bar starts in (decision 2), so the bars are one family by default, and the world shows between the groups, where a strip held only empty bar. The maintainer's review asked for screen space over full-width strips.
  - *Cost.* The pills lie over a busy scene and are a little harder to read than a strip, and nothing marks the top edge of the window. Full width is one choice away in Bar style.
- **The top bar keeps its place.** It does not move by drag, as a pin bar does (decision 2): it is at the top of the window, or at the bottom where the build allows it (rule 8.8). Its pins move one at a time.
- **On a narrow window** the top bar gives way in order: the place name narrows, the optional status parts fold, the top bar pins drop their names, the command field becomes its icon, and last the status area moves under the top bar. The clock and L$ never fold.

**Why.** The top bar stays short for people who want it short and grows by their own hand. The generated Menu costs one button and no upkeep, and classic users find the same names in the same menus. The status area holds what the classic status bar held, because people glance at it all evening (the exception in rule 2.10). The first in-game test showed that all of it at once crowds the corner, so only board 1's set shows by default; the frame rate is back in it because people check it all evening, and in colour with its number it is a glance, not a reading. Settings moved into the Menu to make the Menu the one door to things: the top bar keeps what is used many times a session, and Settings is opened a few times a week. Upload is the other way round for anyone who makes things: it is used often. Alone between the field and the balance it read as an orphan icon; next to Map it reads as an action with a word, in the group of things you open. Chat left the top bar because most people reach it by key and what the pin added was its count, which the chat chip keeps, in the place where things that wait are counted. The bar styles are there because a full-width strip costs world view all evening and the maintainer prefers the space: in every style the same controls stay in the same places, the field on the centre line (rule 8.3), so nothing has to be learnt again, and the pin bars have the same three. Fit to content is the default because every bar starts in it, so the bars are one family, and between the three groups the world shows where a strip held empty bar. The top bar keeps its place because it is the anchor of play: the Menu, the field and the status area are always where people look for them, on every screen and in every screenshot.

**Cost.**

- Build, People and Search lose their default buttons; people who used them daily pin them once.
- Settings is one click further away: Menu, then Settings (`Ctrl+P` is unchanged). In return the top bar is cleaner.
- Upload takes a word's width in the left group, so the left group is wider than the right, and the two are no longer near mirror images (rule 8.3; the field stays on the centre line).
- Chat has no button at rest; see the chat chip above for its cost.
- The frame rate is one more part in a status area that is meant to start short.
- A browse costs one click more than a permanent menu bar.
- The Menu shows classic wording and clutter as it is. Cleaning labels is work in the menu files and would change classic too.
- By default the pills float over a busy world and are harder to read than a strip, and nothing marks the top edge of the window; No background is harder still. In Full width the bar takes a strip of the world. No background is the hardest to read and puts the most edges on screen.
- Three styles where there was one look: one more choice to explain, and two people's top bars may not look alike in screenshots and support.
- The top bar cannot be dragged to another edge; someone who wants it elsewhere has only what the build allows.

**Before.** An earlier draft had Inventory and Snapshot on the top bar and every status part shown. The first build had the floating pills and the More menu. Until the design owner's decision of 2026-11-22, Settings was a word on the top bar beside the status area, there was no Upload button, and the frame rate was off by default. Until the owner's further follow-up the same day, the top bar always had its full-width background. Then, until the owner's decision on the bars that evening, it had a background switch, "Show this bar's background", on by default; off, it drew what Fit to content draws now. Until then too, rule 8.8 said the top bar could be moved like a panel. Until the owner's decisions after the maintainer's review of board 6, the Menu button had its word beside the icon, the top bar started in Full width, Chat was a default pin on it whose badge counted the conversations that wrote to you, and Upload was an icon alone at the top right, just left of the status area.

---

### 1.1 The place field

**Question.** How does someone get to a landmark, or to any place they know by name?

Most people use landmarks by clicking the location at the top and typing a few letters of the name, and most move between a few regular places. The classic interface spreads the job over six surfaces: landmarks in the inventory, a favourites bar, the star in the location bar, the location field's list, the Places window with its two tabs, and the map's landmark list.

**Considered.**

- **A. The place is the field.** A click turns the place chip into a text field in its own place, with the name selected and a short list of places under it.
- **B. A Places card under the chip.** The chip stays a chip; a card opens under it with a search field on top, the favourites, three recent places, and doors to About this place, the landmark folders and the teleport history, each one level in. Nothing on the top bar is covered and the folders can be browsed there. It shows more on open, the letters appear a row below the name that was clicked, and it is a second search field beside the command field.
- **C. One search box.** The chip is a label; its click opens the command surface with a Places token in the field, and a favourite can be pinned to a pin bar. One search to build and learn, and the widest list. It moves a small errand to the middle of a dimmed screen, adds two ideas (the token, a pin that is a place) and is the most to build.

**Chosen: A** (the design owner, 2026-11-23; rules 1.7, 2.2, 2.7, 2.9, 3.1, 5.3, 5.4, 7.3, 7.4, 7.8, 8.1; board 1c).

- **The field.** A click on the place chip, or `Alt+L`, turns the chip into a text field where it stands. The field runs from the chip's left edge to the end of the left pill, so nothing on the top bar moves; Home, the star, Map and Upload are covered until it closes. It is the pill's shape: 22 dp high, radius 11 (rule 5.4). The name is selected, so the first letter typed replaces it.
- **Empty, the list is short.** The favourites first, six at most and then "Show N more" (rule 1.4), then the last three places that are neither a favourite nor where you are, without repeats. The teleport history is never listed here.
- **Typed, it is one ranked list** of at most eight rows: favourites, then landmarks from any folder, then places visited, then regions, then "Search Second Life for ...". A name that matches in full goes first. The matched letters are semibold (rule 5.5). Each row ends with where it lives ("Favourites", "Landmarks › Travel", "Teleport history", "Region"; rule 3.1), so a landmark saved long ago is found by any part of its name and shows its folder.
- **`Enter` takes the highlighted row** (rule 7.3), and the first row is highlighted as soon as something is typed. The arrow keys choose another row. `Esc` closes the field and puts the name back; the field and its list are one level (rule 2.7). The list's footer shows these keys (rule 7.4).
- **Region rows arrive late.** A region's name is looked up on the grid, so its row comes a moment after the others. It joins under the rows already shown, above the search row, and never moves the highlight. A whole region name typed and sent before the answer is back still goes to the region when no row matches in full, as the classic location field does.
- **A SLURL, pasted or typed,** turns the list into one row that says where it leads, "Go to Mossbank (128, 96, 24)". Region/x/y/z and plain x/y/z are read the same way, as the build reads them.
- **The key is `Alt+L`** (rule 2.2: every surface has the click and a key). It is the classic key of the Places window, and the place field is now the everyday door to places, as `Ctrl+P` went from Preferences to Settings. `Ctrl+L` is Link in the Build menu and `Alt+D` turns the camera, so the two keys a web browser uses were not free. The classic Places window keeps its row in the Menu, under Me, and its place in the command surface.
- **The star means Favourites.** Hollow: one click puts the place you are at into the favourites, with no window and no folder question, and a note says so. Filled: this place is a favourite. A new favourite is a landmark in the inventory's Favorites folder, named after the parcel as classic names a landmark.
- **Where the place already has a landmark in another folder,** the star puts a copy of it into Favourites, under the name it has, and leaves the original where it is. This is what the classic favourites bar does with a landmark dragged onto it. A link would be cleaner, but a link in the Favorites folder is not shown by the classic favourites bar and is not found by the landmark search, which both look for landmark items only. A landmark that cannot be copied gets a new favourite made for the place instead.
- **Removing a favourite never loses a place.** A click on the filled star, or "Remove from favourites" on a favourite's right-click menu in the list, moves the favourite to the Landmarks folder, never to the Trash (the design owner, 2026-11-23). A note says where it went and offers Undo. If the place had another landmark already, the two now sit side by side; deleting one stays the user's choice, made in Inventory.
- **About this place** is the first row of the chip's right-click menu (rule 7.8), and stays in the Menu (World, About land) and in the command surface.
- **The full teleport history and the landmark folders** are not in the list. Teleport history keeps `Alt+H` and its row in the Menu, under Me; the folders are in Inventory and in the classic Places window (rule 1.7). The command surface finds both windows.
- **While RLVa hides the location** the star is hidden and the field does not open, as built.

**Why.** It is the habit people already have, with nothing added: click the name, type, `Enter`. The letters appear where the click was. The list holds only places, so the long history that cluttered it is gone and nothing took its place. There is no new idea to learn and no new word. What the short list leaves out has other doors, where people who browse already go.

**Cost.**

- Map and Upload are covered while the field is open. They return on `Esc` and after the teleport.
- About this place is no longer under the click. It needs a right-click, the Menu or `Ctrl+K`.
- The list has no visible door to the landmark folders or the full history. Someone who does not type has to know the Menu or the keys.
- `Alt+L` no longer opens the classic Places window in the new interface.
- A place that already had a landmark elsewhere has two after the star: the original and its copy in Favourites.
- The field has to be built into the top bar itself, with the star's new meaning, the ranking and the region lookup (engineering notes).

**Before.** Until the design owner's decision of 2026-11-23 the place chip opened About Land in these documents. The build had moved on from that: its click opened a bubble under the chip with an address field and, with nothing typed, the whole teleport history and every address typed before, up to 48 rows; `Enter` sent the typed text and never took a row. The star was lit for a landmark in any folder and opened a second list, whose first row opened the Add landmark window with its name and folder questions.

---

## 2. Pins and pin bars

**Question.** Where do the classic toolbars' commands go, and how do people keep 10 to 20 actions one click away without covering the world?

**Considered.**

- **A. A pull-up tool grid** that hides on a timer (the first build). Breaks 2.6, and a timer is unpredictable.
- **B. Pins on the top bar only** (an earlier draft). The top bar holds a handful next to the centred field.
- **C. Icon-over-label side pin bars.** Tried: 86 dp wide and 48 dp tall. Too much world.
- **D. Pin bars on any edge, slim, never hidden on a timer.**

**Chosen: D** (rule 1.8; boards 1, 5, 5b).

- **Defaults:** one bottom pin bar with Speak, Inventory, Appearance and Snapshot, icon and name, on one rounded surface at the bottom centre (Fit to content), which starts collapsed to its edge tab, because Auto-hide bars is on by default (below); the side edges empty. A side pin bar, once it has pins, starts the same way, in Fit to content and collapsed. The top bar's default pins are Map and Upload (decision 1). Someone whose classic toolbars were customised gets those, edge for edge, the first time. The 22 classic default buttons are too many for a first screen.
- **Sizes:** side pin bars 44 dp wide, icons only, pins centred along the edge, the name shown when the pointer rests on a pin. Bottom pin bar 28 dp, icon and name. Each pin bar has a names switch and a bar style.
- **A bar style for each bar, with Apply to all bars** (the design owner's decision, 2026-11-22; board 1b). It replaces the background switch, "Show this bar's background", which every pin bar had, on by default. Each bar, the top bar and each pin bar, has one of three styles:
  - *Fit to content,* the default for every bar: one slim rounded surface wrapping just the bar's pins, where they were, in the raised surface, with the world around it, centred on its edge.
  - *Full width:* the solid strip along the whole edge.
  - *No background:* each pin on its own small pill of the raised surface, so that it reads (rule 10.2).

  In the last two the bar takes no strip of the world view (rule 2.4), and only its pills are the bar: a press between them reaches the world (rule 7.13). A right-click on a bar's empty space or on any pin gives "Bar style ›" with the three, the current one checked, and under a line "Apply to all bars", which gives every bar, the top bar included, the style chosen.
  - *Considered.* One style for all bars, set in one place. A style for each bar only. A style for each bar, with Apply to all bars. And for the choices: the switch, Full width or No background, or the three.
  - **Chosen: a style for each bar, with Apply to all bars, and three choices.** Each bar has its own because the bars differ: the top bar holds the field and the status area, a side pin bar is a column of icons, the bottom pin bar a row of names, and what suits one need not suit another; a bar's names and its background were already set for each bar. Apply to all bars is there so that someone who wants one look sets it once, not on every bar. Fit to content is the middle way the switch lacked: one calm surface, less world covered than the strip, easier to read than loose pills.
- **A side pin bar starts in Fit to content** (the design owner's decision, 2026-11-22; boards 1b, 5, 5b and 6).
  - *Question.* Which bar style does a side pin bar start in? It usually holds a few icons, three to six, and in Full width its strip runs the whole edge, from the top bar to the bottom pin bar.
  - *A. Full width, like every bar* (until this decision). One look for every bar, a background that marks the whole edge, and the continuous L with the bottom pin bar.
  - *B. Fit to content.* One slim surface round the pins, centred on the edge; the world above and below it.
  - *C. No background.* Each icon on its own pill: the least surface, but the most edges, and the hardest to read over a busy world (rule 10.2).
  - **Chosen: B.** At first for side pin bars only; the bottom pin bar and the top bar followed later the same day (below, and decision 1). The style can still be switched per bar, and Apply to all bars still gives every bar one look.
  - *Why.* A full-height side strip takes world for empty space: the icons fill a short stretch in the middle, and the rest of the strip is background. The maintainer's feedback was that the screen-side strips do not earn their space. Wrapping the icons gives that room back, and one surface reads better over the world than loose pills.
  - *Cost.* The bar's background no longer marks the whole edge. The continuous L with the bottom pin bar exists only when a side bar is set to Full width. A collapsed bar is a short tab, 88 dp, whatever its style. A fitted bar has no empty space, so it is dragged by its grip. The Add slot makes the surface grow at its end while the pointer is on the bar.
- **The bottom pin bar starts in Fit to content and collapsed, and comes out on pointing** (the design owner's decisions: the style on 2026-11-22, settling the point left open with the maintainer; the collapsed start on 2026-11-23, after talking with the maintainer; boards 1 and 5b).
  - *Question.* Which style do the top bar and the bottom pin bar start in, and does a new account's pin bar start on screen? The maintainer's review found a strip the width of the window a waste for four pins, and asked for the pins "all in one spot", hidden by default.
  - *Bar defaults, the options.* A: both Full width (until this decision). B: the top bar Full width, the bottom pin bar Fit to content. C: both Fit to content. D: the top bar Fit to content, the bottom pin bar No background.
  - *A new account's pin bar, the options.* A: on screen, with the four default pins. B: collapsed to its edge tab, peeking on pointing. C: hidden until switched on.
  - **Chosen: C for the bars, after B was first chosen (the top bar followed in decision 1), and B for a new account, after A (until 2026-11-23).** The four pins sit on one slim surface at the bottom centre, about a third of the width where the strip ran the whole window. A new account's bar starts collapsed: a short tab at the bottom centre, 88 by 12 dp, with its grip (board 1). Auto-hide bars is on by default, so a rest of 150 ms on the tab brings the bar out over the world, and it folds 300 ms after the pointer leaves. A click on the tab keeps the bar open, and then it never folds by itself. A side pin bar that gets pins starts the same way. The top bar is unchanged: always shown, in Fit to content. The first time, a hint stands just above the tab, touching what it explains (rule 8.1): "Your buttons are here. Point at the tab to show them, click to keep them open." It shows once, for a hint's eight seconds (rule 3.5), and Menu, Help has it again.
  - *Why.* A strip the width of the window for four pins is mostly empty bar; a fitted surface gives the world back on both sides, and folded it gives back the rest. The maintainer's argument, which the owner took: surfaces can be bigger and easier to read when everything else is out of the way, and Slipstream's picture deserves the whole screen. The pins are a rest of the pointer away, in the place they always are, and whoever wants them in view clicks the tab once. "All in one spot" already holds: one pin bar by default, the sides empty.
  - *Cost.* A new user does not see Speak, Inventory, Appearance and Snapshot until they point at the tab. The hint shows once, for eight seconds, and can be missed; after it only the tab and its grip say that something is there. Every use of a pin starts with a 150 ms rest, Speak included. A pointer that rests near the bottom edge brings the bar out over what was being looked at. Kept open, the surface lies over a busy world, 28 dp at the bottom centre. The Stand up pill rides on the bar's edge, so it moves each time the bar comes out or folds (decision 5).
- **No line on pin bars,** only their background; the top bar keeps its bottom line in Full width. A side pin bar and the bottom pin bar, both in Full width, meet as one continuous L; in Fit to content, the default, neither reaches the corner.
- **Moving pins is drag and drop.** Drag a pin to another bar or edge, or along its bar to reorder. While dragging, the bars that can take it light up (the one under the pointer most), an empty edge shows the outline of the bar it would get, and a gap opens where the pin will land. The right-click menu stays, on any pin and on a bar's empty space: Move this pin to (Top bar, Left edge, Bottom edge, Right edge), Open panel on pointing (on a pin that opens a panel), Move this bar to (Left edge, Bottom edge, Right edge), Show names on this bar, Bar style, Keep this bar open (while Auto-hide bars is on), Unpin. It is the precise way and the keyboard way.
- **A whole pin bar moves by drag too** (the design owner's decision, 2026-11-22). Drag a bar's empty space, or its grip, to another edge; in Fit to content and No background the bar has no empty space, so its grip is the handle. While it is dragged, the edges that can take it light up as for a pin: an empty edge shows the outline of the bar it would get, and a pin bar already on an edge lights up with a hint that the pins will be added to it. Dropped on an empty edge, the bar moves there with its pins and its switches. Dropped on an edge that already holds a pin bar, its pins are appended to that bar in their order and take that bar's switches and style; the two are one bar. A single pin still drags alone. A pin bar goes to the left, bottom or right edge; the top bar takes pins one at a time and does not move by drag (decision 1). "Move this bar to" in the right-click menu does the same without a drag.
  - *Considered.* Moving a bar pin by pin only (until this decision). A menu item only. Dragging the whole bar. And on an edge that already holds a bar: refusing the drop, swapping the two bars, or merging.
  - **Chosen: drag the whole bar, and merge on an occupied edge.** Moving a bar of five pins one pin at a time is five drags; dragging the bar is one, and it is how people expect to move a toolbar. Refusing the drop would make people empty the edge first, and a swap moves a bar they did not touch. Merging keeps every pin, in its order, at the end where it is easy to find.
- **Collapse, on every pin bar: a grip while open, the edge tab when collapsed.** While the pointer is on an open bar, a grip shows on the bar's inner edge, inside the bar's own shape: a pill 3 by 24 dp at the middle of that edge (boards 5b and 7b, with the Add slot). One click on it folds the bar. Nothing is drawn beside an open bar. A collapsed bar is its edge tab (boards 1 and 5): a short raised tab flush with the screen edge, 88 dp long and 12 dp deep, centred on the bar's centre, with rounded corners toward the world and the same grip mark in it, 24 by 3 dp. A side bar's tab is the same tab turned, 12 by 88 dp. Nothing else of the bar shows, in any bar style. The tab takes the pointer 4 dp beyond its drawn shape on each free side. With Auto-hide bars on, a rest on it brings the bar out, and one click on it keeps the bar open. Board 5b shows the three states, and a peeking bar, side by side at twice the size. An open bar shows no handle at rest. The grip does not show while a mouse button is held, during a drag or in mouselook. "Keep this bar open" in the right-click menu of every pin does the same from the keyboard: ticked, the bar stays; unticked, it folds. All of this is while Auto-hide bars is on; with it off no bar shows a grip or a tab (below). Each bar remembers its state. A panel docked to a side edge collapses the same way, by the same grip to the same tab (decision 3; board 10).
- **The handle options considered.** Until this pass the open bar carried a 44 by 12 dp tab at the middle of its inner edge, at rest, while the collapsed bar was the full-edge strip: two shapes for one control, and the tab read as too narrow and out of place.
  - *A wider tab, at rest.* Easier to hit, but still a second shape, and a bump in the world on every bar for an action most people use rarely. It fails the test of rule 2.1.
  - *The full-edge strip at rest, on the open bar too.* One shape and easy to find, but it adds 12 dp to every bar all the time: the bottom pin bar would take 40 dp of the world instead of 28.
  - *Collapsing from the bar's own edge, with no extra shape.* Nothing added, but the target is the 3 dp between the pins and the bar's edge, or else it eats into the pins, where a near miss folds the bar.
  - *A handle shown only on pointing, as the Add slot is.* Nothing at rest; whoever reaches for a bar sees it.
  - *The full-edge strip, shown on pointing* (chosen until the owner's review of 2026-11-22). The shape of the second option with the timing of the fourth. Beside an open bar or panel it read as a second surface, a dark slab that was not the bar.
  - **Chosen: a grip inside the bar's own shape, shown on pointing, and the strip only when collapsed.** The grip is the mark the strip already carried at its middle, so the open and the collapsed state share one sign. Nothing is added beside the bar.
  - *The collapsed state as a strip as long as the bar* (until the owner's review of board 1, 2026-11-23). Under four pins it was 406 dp of raised surface along the bottom edge, too big for a thing that only says something is folded here.
  - **Chosen for the collapsed state: a short tab,** 88 by 12 dp with the grip mark in it, the length the maintainer's build gives its folded tool grid. It is the same for every bar and for a docked panel, so that everything folded has one look (rule 2.3). The open bar keeps the design's own shape: fitted, with icon and name.
- **Peeking: a collapsed bar that opens on pointing,** and on by default since 2026-11-23 (the design owner's decisions, 2026-11-22 and 2026-11-23).
  - *Question.* Should a pin bar hide by itself? Collapse already gives the world back; what it costs is clicks. One pin on a collapsed bar takes three (the tab, the pin, the tab) and moves the world view twice. Can a pin on a collapsed bar be used without opening the bar for good, without a bar that leaves on a timer?
  - *A. Collapse only.* Safe, but the most compact layout stays the clumsiest.
  - *B. Auto-hide as a per-bar mode.* A third state that looks like collapsed and behaves differently.
  - *C. Auto-hide replaces collapse.* The tool grid of the first build again (option A above), which failed because hiding was its only behaviour, by default.
  - *D. A collapsed bar peeks from its tab.* No new state and no new shape.
  - **Chosen: D.** At first it was a switch per bar, "Open bar on pointing", off by default; on by default since the owner's decision of 2026-11-23; and, since the maintainer's proposal the same day, part of the one preference Auto-hide bars (below), with no switch per bar. A collapsed bar opens beside its tab after the pointer rests on the tab for 150 ms; it lies over the world (rule 2.4), so the world view does not move; it goes back to the tab 300 ms after the pointer leaves the bar and the tab; it never goes while a pin on it is held, a menu from it is open or the microphone is live from it (rule 2.5). A click on the tab still brings the bar back for good. These are the numbers of a pin that opens its panel on pointing (rule 2.3), not a second pair. A collapsed panel does not peek.
  - *Why.* The world kept clear and the compact bars testers asked for are one layout, 12 dp per edge, and peeking makes it usable: one pin is a rest and a click, and the world view stays still. It was off by default while a bar started open: collapsing was then the user's own act to clear the world, and a bar that came back under a passing pointer would have undone it. Now that a bar starts collapsed, the peek is how its pins are reached at all, so every folded bar peeks, and whoever wants the pins in view keeps the bar open or switches Auto-hide bars off. The 150 ms rest stops a pointer that only passes the edge from opening the bar. The 300 ms grace stops the bar vanishing when the pointer slips off it on the way to a pin. The grace delay is not the timer that rule 2.6 forbids: the rule keeps what the user opened or placed, and an open bar still never hides on its own. A peek was never opened for good; the pointer called it and the pointer leaving ends it, as with a panel out from its pin, and the 300 ms only waits to be sure the pointer has left. What comes back is the collapsed state the bar was in, and a bar left alone never changes by itself: one that a click opened stays open.
  - *Cost.* A pointer parked on an edge holds a bar out. In a window, or on an edge shared with a second monitor, the pointer does not stop at the tab, so peeking there takes aim; in fullscreen the edge stops it. Speak on a collapsed bar costs a 150 ms rest before every sentence. A bar that is folded and does not answer the pointer no longer exists. A peeking bar sits 12 dp further in than an open one, beside its tab, so that the tab stays under the pointer; its top edge reaches 44 dp, and the stream and the Chat panel start at 48 dp to stay clear of it (decision 6). A collapsed panel does not peek; a panel that should come out on pointing is pinned (decision 3). One stored flag per bar: kept open or not.
- **Auto-hide bars is the one preference** (the maintainer's proposal, taken by the design owner, 2026-11-23; boards 1b, 3 and 5b). It is a row of Settings, Interface, and a switch in the Menu, under Status bar, the same component in both places (rule 1.5); it is in the command surface, like every Menu item. It is on by default. On, every pin bar rests as its tab, peeks while pointed at, and stays out once it is kept open: by a click on its tab, or by Keep this bar open in a pin's right-click menu. The grip on a kept-open bar folds it again. Off, every bar is shown, no tab and no grip is drawn, and nothing folds; which bars were kept open is remembered for when it is switched on again. It takes the place of three things: the per-bar switch Open bar on pointing, the row Collapse this bar in a pin's menu, and the Menu's switch Hide pin bars, which folded every bar at once.
  - *What it covers.* Pin bars only. The top bar is always shown. A panel docked to a side edge keeps its own collapse and does not peek (decision 3). The maintainer's words were "static UI", and the bars are that: launchers that sit still. A panel is a surface someone opened to read or work in, and one that left when the pointer did would take the work with it (rule 2.6).
  - *Considered.* A switch on every bar (until this decision: a setting per bar for what is one wish, the world clear or the bars in view); auto-hide for docked panels too; a different name for the Menu's row (two names for one preference); and a way to fold a single bar while the preference is off (a third state, folded and deaf to the pointer, that nobody asked for).
  - *Cost.* One bar cannot auto-hide while another never does, except by keeping the second open. With the preference off nothing folds a bar. The name says "bars" and the top bar is not one of them.
- **When pins do not fit** on a bar, its last slot becomes a "more" list of the rest.
- **The Add slot** ("+ Add" at the end of the bottom pin bar, "+" at the end of a side pin bar) shows only while the pointer is on that bar. The side pin bar's "+" says its name on hover and is on the list of rule 4.7. Pins are also added from the Menu, the command surface and by drag, so pointing is not the only way (rule 2.2). Considered: keeping it at rest, and dropping it.
- **Speak is held:** any release or loss of the mouse stops it. Run from the command surface or from a "more" list it toggles instead.
- Pins are saved per account. If the saved pins cannot be read, the defaults load and the saved data is left alone until a pin changes.
- **A pin can open its panel on pointing** (the design owner's decision, 2026-11-22; board 1b). "Open panel on pointing" is a switch per pin, off by default, in the pin's right-click menu. Only a pin that opens a panel has it (rule 2.10). With it on, a rest of 150 ms on the pin slides the panel out beside the pin at its own size, over the world; it goes 300 ms after the pointer has left the panel and the pin, and never while it is in use (rule 2.5); a click on the pin keeps it. It takes the place of the pull-out placement, and the reasons and costs are in decision 3. The bar's own switch of that time, "Open bar on pointing", is gone since Auto-hide bars (above).

**Why.** People who use many commands spread them over two edges; slim bars keep that cheap. The line was dropped because bars only exist on edges that hold pins, so the lines drew a frame round the world that stopped on one side. Dragging is how people expect to move things on a bar, a pin or the whole bar; the menu keeps it reachable without a mouse. Each bar has its own style because the bars do different jobs, and Apply to all bars serves whoever wants one look. The Add slot shows only on pointing because at rest it would fail rule 2.1 (after 20 idle seconds only the top bar and the default pin bar's tab are on screen) and add a fifth item to a bottom pin bar budgeted at four (rule 1.4). On pointing it still tells anyone who reaches for a bar that it can hold more. Collapse works on every bar because the bottom pin bar is the one everyone has: someone who wants the world clear for a while can fold it and get it back in one click, and Auto-hide bars, one preference in place of a switch on every bar, says it for all of them from the Menu, where the other layout switches are. The grip was chosen for the open bar because a tab beside a bar reads as a second surface, and a mark inside the bar's own shape adds nothing to the screen. It is also the mark at the middle of the collapsed tab, so the open and the collapsed state share one sign in one place, the bar's inner edge. It shows on pointing because collapsing is an occasional act: at rest it would be a control with no everyday task (rule 1.1) and one more shape after 20 idle seconds (rule 2.1). The collapsed tab is short because all it has to say is that something is folded here, and a strip as long as the bar said it too loudly. It is the same on every bar and every panel, so it is learnt once. It lies on the screen edge, where the pointer stops by itself, which makes up for some of its size. A tab carries only its grip, no icon and no name, so it is not taken for a pin. The right-click menu and the Menu switch keep it reachable without pointing (rule 2.2).

**Cost.**

- More layout state to store, migrate and reset.
- A pin bar in Full width takes world space.
- Drag and drop adds pointer state, and a click must not become an accidental drag: a drag starts only past a small threshold.
- A drag that starts on a bar's empty space must not be mistaken for a click into the world behind: the press belongs to the bar (rule 7.13), and the bar moves only past the same small threshold. A press that does not move does nothing, so a click there that was meant for the world is lost.
- Open, the grip is a small mark, 3 by 24 dp with a larger area round it that takes the click. On a bar it lies over the edge of the pins beside it, so a click meant for the very edge of a pin folds the bar instead; one click on the tab undoes that.
- A merge is not undone by dragging back: the merged pins are one bar, and are moved out again pin by pin, or by Reset the layout.
- The bar style is one more choice to explain, three where the switch had two, and a submenu where there was a check. Apply to all bars exists so that people who want one look need not set it on every bar.
- Pinned inventory items stay on the hidden classic toolbars for now. The bottom pin bar's "more" list shows them greyed as "Classic toolbar only".
- The Add slot only hints to someone who already points at a bar. A new user who never does learns pinning from the Menu and the command surface.
- Nothing at rest says a bar can fold. Someone who never points at a bar learns it from the Menu's Auto-hide bars switch or a pin's right-click menu.
- The click that folds a bar and the click that brings it back are no longer aimed at the same shape: a small grip, then a short tab.
- A collapsed bottom pin bar hides the default pins until its tab is pointed at or clicked, and that is how every new account now starts.
- The folded tab is a small target, 88 by 12 dp with 4 dp of grace round it, where the strip was as long as the bar. In a window, where the pointer does not stop at the edge, it takes aim.
- One more stored state per bar, and one preference that shows in two places, Settings and the Menu.

**Before.** The boards drew "+ Add" on the bottom pin bar and "+" on a side pin bar at rest. Until 2026-11-22 only side pin bars collapsed: the bottom pin bar did not, because collapsing it wins back only 16 dp and hides the default pins. Then, for part of that day, every open bar carried a 44 by 12 dp tab at rest. Until the design owner's decision later that day, a collapsed bar answered only a click. Until the owner's decision on the bars that evening, each bar had a background switch, on or off, and a bar moved only pin by pin. Until the owner's decision on side pin bars after it, a side pin bar started Full width and ran the whole edge. Until the owner's decisions after the maintainer's review of board 6, the bottom pin bar started Full width, a 28 dp strip across the window. Until the owner's review of the Settings boards, an open bar showed the edge strip along its inner edge while pointed at. Until the owner's decision of 2026-11-23, after talking with the maintainer, a new account's bottom pin bar was on screen from the first login, and Open bar on pointing was off by default: the four pins were held to be what a first-week user needs in view (rule 1.1), and a peek was something to ask for, so that a bar its user had folded did not come back under a passing pointer. The maintainer's argument turned both: surfaces can be bigger and easier to read when everything else is out of the way, and Slipstream's picture deserves the whole screen. Until the maintainer's proposal the same day, each bar had its own switch, Open bar on pointing, in a pin's right-click menu beside Collapse this bar, and the Menu had a switch, Hide pin bars, that folded every bar at once. One preference, Auto-hide bars, took the place of all three, because the wish behind them is one: the world clear, or the bars in view. Until the owner's review of board 1 on 2026-11-23, a collapsed bar was the edge strip: 12 dp deep and as long as the bar, the whole edge in Full width, with a grip mark 3 by 40 dp. It was too big, and the folded state became a short tab.

---

## 3. Where panels live

**Question.** People arrange a viewer to suit themselves, and a fixed arrangement is the first thing they fight. Where do panels go, and who decides?

**Considered.**

- **A. Fixed homes** (the early drafts). Tidy; wrong for anyone whose habits differ.
- **B. Free windows everywhere** (classic). Every feature brings its own window and the world disappears.
- **C. Default homes, one panel type, a few placements, the user's choice.**
- For a panel that comes out only while it is pointed at: a fourth placement, pull-out, with a tab of its own on the screen edge (until the owner's decision of 2026-11-22), or a switch on the panel's pin.

**Chosen: C** (rules 2.3, 2.4, 8.1, 8.7, 8.8, 11.2; boards 6, 7c and 10).

- **Three placements for every panel:** docked in an edge or a corner; floating over the world; or in its own window. All three are part of the design from the start, not added later.
- **A panel that comes out on pointing is a pinned panel** (the design owner's decision, 2026-11-22). There is no pull-out placement and no tab on the screen edge. A pin has a switch, "Open panel on pointing", off by default, in its right-click menu (decision 2; board 1b). With it on, a rest of 150 ms on the pin slides the panel out beside the pin, at its own size and over the world, and it goes 300 ms after the pointer has left the panel and the pin. Its size is remembered and changes from its free edges while it is out; a resize drag does not send it away (rule 2.5). A click on the pin opens the panel for good, in the place it lives, as a click on any pin does. The switch is kept per pin.
  - *Why.* A pull-out tab and a pin showed the same thing, the panel's icon, at the edge of the screen. One opened its panel on pointing and the other on a click, and a panel could have both on screen at once. They were two ideas for one need: this panel, near, without keeping it open. A pin already says where the panel is called from, so the pointing goes there.
  - *Cost.* A panel must be pinned before it can come out on pointing. The switch lives in a right-click menu and is off, so most people will not find it. Out on pointing, a panel shows beside its pin, and kept by a click it opens where it lives, which can be somewhere else. A pin bar that is collapsed hides the pin, so the panel then waits behind two things.
- **A docked panel sits at its own size** (the design owner's decision, 2026-11-22, after the maintainer's review of board 6; boards 6, 7c and 10). It sits in the edge or the corner it was dropped in, at its own size, sized to what it holds, and resizes from its free edges and its free corner (the grip). Dragging a free edge to the screen edge, a side panel's top or bottom edge for instance, stretches it to the full height of that edge, and it keeps the full height when the window is resized; dragging it back gives it a size again. Two panels docked at one spot become tabs (rule 8.7), as People and Settings do on board 6. A docked panel never covers the top bar: it starts under it, whatever the top bar's style.
  - *Question.* How big is a docked panel? Until this decision it ran the full height of its edge, from the top bar to the pin bar, and only its width could be changed.
  - *A. Full height of an edge* (until this decision). A full column of the world for every docked panel, however short its list, and it cannot be made shorter.
  - *B. Snapped at its own size,* in an edge or a corner, resized from its free edges, two at one spot as tabs. A long list scrolls sooner, and nothing ever fills an edge.
  - *C. Own size, with a stretch to full height on request:* B by default, and a drag of a free edge to the screen edge snaps it to full height.
  - **Chosen: C.** The maintainer's review found that a full column does not earn its space, and on a short list such as People most of it is empty; B answers that, and it is what putting a window in a corner means. But Inventory, Contacts and Settings are long lists that people scroll all evening, and for them the full column is the point (boards 7c and 10), so C keeps it as the person's own choice, at the price of one snap at the end of a resize that has to be handled anyway.
  - *Cost.* A long list scrolls sooner at its own size. Seven spots to snap to and remember (three edges, four corners). Two kinds of docked panel to store and explain, and the stretch is found only by resizing. A panel at its own size lies over the world (rule 2.4); only a stretched one narrows the world view, once the 3D view can shrink at the sides (#918).
- **Docking is done by dragging, with a snap preview** (the design owner's decision, 2026-11-22, after the maintainer's review; board 6). Drag a panel by its header against an edge or into a corner: the spot it will take lights up before you let go, with a hint that names it ("Let go to dock in the bottom-right corner"), and a dashed outline marks where the panel was. Let go anywhere else and it floats. The "where it lives" menu (the header's ⋯ button) keeps its rows, Dock left, Dock right, Dock at the bottom, Float, as the keyboard way and the exact way, so dragging is never the only way (rule 2.2); it is no longer shown as the way to dock.
  - *Question.* How does someone put a panel in an edge or a corner? Until this decision the "where it lives" menu was the way the boards taught, with a drag of the header to an edge as a second way.
  - *A. By the "where it lives" menu:* open ⋯, choose a row. Placing becomes reading, and words cannot say which corner or what size.
  - *B. By dragging, with a snap preview,* the menu kept in ⋯.
  - **Chosen: B.** The maintainer's review asked for docking by putting the window where it should go, not by buttons, and it is how the build's docking already works. One gesture chooses the spot and keeps the size, which a menu of words cannot do.
  - *Cost.* Snap zones, a preview and a threshold to build and tune. A drop near an edge snaps even when someone meant the panel to float there, so the zones must stay narrow. Nothing at rest says a header can be dragged; the menu is still there for whoever looks.
- **Own window** (#1013): the renderer opens a second operating-system window for the classic pop-out, and the native-only windows (Weather, Pose Studio, Pose Creator) use it: their "where it lives" menu has Float, Own window and Back to its first place, and Own window is ticked while the panel is out. The new interface's panels (People, Inventory, Conversations, Settings, Profile) do not have the row yet.
- **One header on every panel:** where it lives, then close (rule 8.5), with Back first on a page that is one level in. A docked panel stays until it is closed. Considered: a third button between them, keep it open (in the design and the build until 2026-11-22; see Before).
- **Panels at one spot share it as tabs** (rule 8.7): one edge, or one corner.
- **Only a stretched panel takes its room from the world view** (rule 2.4); a panel at its own size lies over the world, as a floating one does. Stretching on a side edge is refused when it would leave less than 320 dp of world. Until the world view can shrink on the side and bottom edges, stretched panels and Full width bars lie over the world too and are capped at a third of the window (decision 13).
- **Collapse.** A panel docked in a side edge or corner collapses to the edge tab, the shape a collapsed pin bar has (decision 2, which also lists the handle options considered). An open panel shows no tab, and nor does an open pin bar: both fold by the same grip. While the pointer is on the panel, the grip shows on its inner edge, inside the panel's own rounded shape: a pill 3 by 24 dp at the middle of the edge (board 10). One click on it folds the panel to its edge tab, the same short tab a folded pin bar has, 12 by 88 dp along the side edge and centred on the panel's former centre, and the world gets the room back; one click on that tab restores it. One look for everything folded is what rule 2.3 means by folding the same way. Nothing shows at rest. The panel is resized from its free edges, the inner one included: a click on the grip collapses and a drag from the edge resizes. Considered: the tab beside the open panel, as a pin bar then had (this design until the owner's review of 2026-11-22: beside a panel the full height of the edge it was a dark slab 12 dp wide that looked like a separate thing), and a header button for it. "Collapse to the edge" is a row in the "where it lives" menu of a panel docked to a side edge, and is absent from the menu of a panel that is not (rule 2.10). It is remembered per edge. Collapse is manual and stays until clicked; a panel out on pointing follows the pointer and is temporary. A collapsed panel does not peek, as a collapsed pin bar may (decision 2). A user who wants a panel near but out of the way pins it and switches on Open panel on pointing; one who wants it gone until asked for collapses it. A panel docked at the bottom does not collapse. Considered: collapse for a panel docked at the bottom too.
- **No strips at rest.** An edge shows something only for a bar or a panel that is collapsed (its tab). An edge with nothing behind it shows nothing (rule 2.1). Considered: a 12 dp strip on the left and right edges at rest (an earlier draft).
- **The stream, cards, script dialogs and the pin bars move too,** and stay moved; the top bar keeps its place (decisions 1 and 2). "Reset the layout" (in the Menu and in the command surface) restores the defaults. It is in the bad colour, as an action that destroys (rule 6.5).

**Why.** Defaults make the first hour easy; movable panels make the thousandth hour comfortable. A panel at its own size takes only the world it uses, and a drag puts it where the person looks, in one gesture. One panel type keeps "movable" from turning into every feature inventing its own window. A panel that comes out on pointing does so from its pin, because the pin is already the place the panel is called from, and a second mark on the edge for the same panel was one idea too many. A panel docked at the bottom can be pinned and opened on pointing, so it needs no collapse as well. (Pin bars collapse on every edge; their reasons are in decision 2.)

**Cost.**

- A layout engine: docking in three edges and four corners, own sizes and the stretch, tabs, floating, panels out on pointing, collapse, snap zones and their preview, remembered state, reset. It is the largest piece of work in the new interface.
- On a narrow window only one side can hold a stretched panel.
- Shrinking the operating-system window after docking can still squeeze the world below 320 dp; saved sizes are not lost.
- Support and screenshots get harder when no two layouts match. "Reset the layout" and the default homes answer "where is my chat".
- Nothing on screen at rest says that a pin can open its panel on pointing; it is found in a pin's right-click menu.
- An open panel's grip is a small mark, 3 by 24 dp, and shows only on pointing; "Collapse to the edge" in the panel's menu is the sure way. It sits on the edge the panel is resized from, so a click on the grip and a drag from the edge mean different things.
- A panel docked at the bottom gives the world its room back only by floating, or by being closed and opened on pointing from its pin.

**Before.** The early drafts fixed every panel to a place. Until 2026-11-22 nothing on the bottom edge collapsed, the bottom pin bar included. Until the owner's follow-up the same day, the pull-out tab was 24 by 112 dp with the panel's name written down it. Until the owner's decisions after the maintainer's review of board 6, a docked panel ran the full height of its edge between the top bar and the pin bars, the "where it lives" menu was drawn as the way to dock, and a pull-out came out as a full-height column. Until the owner's review of the Settings boards, an open docked panel showed the edge strip beside it on pointing, as a pin bar then did. Until the owner's decision later that day, a panel had a fourth placement, pull-out: "Pull out from the edge" in its menu hid it behind a tab on the screen edge, 28 dp deep and 44 dp long, with the panel's icon, and a rest on the tab slid the panel out as a small window. It was dropped because a pull-out tab and a pin looked the same, the panel's icon at the edge, while one opened on pointing and the other on a click; a panel could have both on screen; and they were two ideas for one need. Board 6 drew it in an inset, a framed box over the world that the owner took for real interface. Until the same day every panel header had a third button, keep it open, between where it lives and close. It switched a docked panel between docked and pull-out, and on a floating panel it was dimmed. With pull-out folded into pins it had no job left: a docked panel stays until it is closed, and a pin's own switch brings a panel out on pointing. Until 2026-11-23 a collapsed panel was a strip as long as the panel.

### 3.1 The Inventory panel

**Question.** What does the Inventory panel show on its face, and where does its link to the classic inventory go?

**Considered.**

- **A. One folder tree with a search field and "Open classic inventory" at its foot** (the boards until the owner's follow-up of 2026-11-22). The built views were dropped, and a link to an occasional window sat on the face.
- **B. The classic inventory's face:** its tabs, its filter row and its gear menu. Everything classic has, and most of it for habit (rule 1.3).
- **C. The built window's three views as tabs, a search field, and the classic inventory in the panel's menu.**

**Chosen: C** (the design owner's follow-up, 2026-11-22; rules 1.3, 4.10, 5.2; board 6).

- **Three views: All, Recent, Worn,** as 28 dp tabs under the panel header, All first and selected the first time. All is the folder tree, folders first, each with its twist; Recent is what was made or received since the last logoff (the classic Recent tab); Worn is what is worn and attached. Recent and Worn are flat lists, each item with the folder it is in. These are the build's views (`LLInventoryRows`).
- **Search:** one field under the tabs, placeholder "Search inventory", drawn muted (rule 4.10). Typing turns the view showing into a flat list of matches, each with its folder.
- **Dense rows** of 22 dp, each with the item's icon (rule 5.2, decision 11).
- **Worn is a word:** a worn item ends its row with "worn", in caption size, in every view, as the build marks it (rule 6.1). The build draws the word in accent; the boards draw it muted, since accent text is a link (decision 11).
- **The classic inventory is in the panel's menu:** "Open the classic inventory" is the last row of the "where it lives" menu (the header's first button), under a line. Nothing on the panel's face links to classic. It is also in the Menu and the command surface, like every window (rule 1.2).
- **Every panel does the same** (the design owner's follow-up, 2026-11-22; rule 1.3): People, Settings and the Edit window keep their classic link as the last row of the "where it lives" menu too, and no panel has one on its face. A new panel ships when it does the whole job, so the classic window is an occasional door; someone who prefers the classic interface switches all of it, not one panel.

**Why.** Recent and Worn answer the two questions people bring to Inventory most after "where is it": what did I just get, and what am I wearing. The build had both and they worked; the boards had lost them. Tabs, because that is how the build draws them and three short words fit the panel's width. The classic inventory is an occasional door: on the face it was a control with no everyday task (rule 1.1) taking a row from the list, and in the menu it stays one click away, in the place a menu's classic link always has, its last row (rule 1.3). Classic stays one link away (idea 2).

**Cost.**

- Each classic window is one click further away and less visible: someone looking for it opens the panel's menu. A panel that does not yet do the whole job would hide the way out people need most, which is why a panel ships only when it does.
- The "where it lives" menu, otherwise about placement, gains a row that opens another window.
- The tabs take 28 dp of the panel's height, a row and a bit of the list.
- "worn" in muted caption text is quieter than the build's accent.

**Before.** Until the owner's follow-up of 2026-11-22, the boards drew Inventory as one tree with "Find in inventory" at its top and "Open classic inventory" at its foot, without the built Recent and Worn views. Until the owner's next follow-up the same day, People, Settings and the Edit window kept their classic links at the panel's bottom left.

---

## 4. Notifications

**Question.** Where do offers, notices, script questions and confirmations appear, and how do they stop piling up?

**Considered.**

- **A. One notification area for everything** (the classic notification well). Offers, chat and confirmations compete in one stack.
- **B. Everything in the stream.** Decisions scroll away.
- **C. Split by what the user has to do, and sort by the notification's type, not by hand.**

**Chosen: C** (rules 9.1 to 9.7; board 2).

- **Cards, top-right:** every non-modal notification with buttons that is not a request: group notices, and notices such as an object returned to you. Actions come from the notification's own buttons, in order of likelihood, Open first on a group notice. The sender's name is a handle (rule 7.9). Open shows the whole notice in its card, in place: the subject, who sent it and when, its text with working links (a long one scrolls inside, at most 240 dp), its attachment in a row with Keep, then Group and Done (filled). Why: the design owner's choice of 2026-11-27; nothing new to place or close, and it cannot end up behind a window. Considered: a reader beside the column (more room for a long notice, but a second box to place and close). Before: Open showed the classic notice beside the column.
- **A request from a person lives in the Chat panel; a request from an object or script is a card top right** (the design owner's decision, 2026-11-23, narrowed 2026-11-24 after the in-game test: "getting whole animation requests in chat is odd"). A request is a notification that asks for an answer. One from a particular person (their friendship, teleport or inventory offer, a group invitation) is a card behind the Requests row of the Chat panel's column (decision 6.11), whether the panel is open or not, and never a card top right. Its actions come from the notification's own buttons, Accept first; Block, Report and Mute are behind the card's more button. Same sender and kind fold into one card with a count ("6 items", "Accept all"). The chat chip counts requests together with the conversations that wrote to you, since both wait in the same panel, and a click on it opens the panel at the newest of them. The bell does not count them: a thing is in one place and is counted in one place (rule 8.6).
  - *A. Cards top right for everything that needs an answer* (this design until 2026-11-23). One column for offers, notices and script dialogs, with the bell counting them; an offer from a friend sat apart from the conversation with that friend.
  - *B. A split:* in the Chat panel while it is open, top right at all other times (chosen for a few hours on 2026-11-23). Two homes for one thing, and cards that moved whenever the panel opened or closed.
  - *C. Always in Conversations,* as the maintainer's build has it (chosen 2026-11-23). In-game, every login filled Nearby chat with your own objects' permission questions.
  - **Chosen: D, by who asks.** A person's request waits where that person is, in the Chat panel. A permission question, an object's item offer or web page, and anything else a script asks is a card top right, like a script dialog, and goes when answered.
- **At most three cards,** newest last. The rest wait in a list that is always the column's last row ("2 more waiting"). Group notices do not fold.
- **The bell** in the status area counts every card waiting top right, those shown and those in the list (board 2: three shown and two waiting, so 5). Script dialogs are not counted. Requests and messages to you are not cards: the chat chip beside the bell counts them (decision 1; 6 on board 2, one conversation and five requests). Considered: counting only the cards behind "N more" (2 on board 2), which would leave no bell while three or fewer wait.
- **One list, in the card column.** The bell and "N more" open the same list, at the end of the column, so opening it pushes nothing; the bell has no dropdown of its own. Considered: a dropdown under the bell.
- **Script dialogs** (llDialog and its kin) open in the same column, as a card that can be dragged by its grip and closed (close ignores it). They name the object and its owner, with Mute and Report behind the more button.
- **The column's order: arrival, and nothing shown moves** (rule 9.8; decided by the design owner). Cards and script dialogs share the column in the order they arrived. A new one goes below what is already shown. An open dialog is never pushed down by a newer card: on board 2 the Lantern Dispenser's dialog arrived first and stays on top, with three newer cards under it. When an item closes, the ones below slide up only after a short pause, and never while the pointer is over the column. A dialog dragged elsewhere leaves the column and stays where it was put (rule 8.8). Considered: dialogs always under the cards (the earlier decision), where each new card pushed an open dialog down.
- **Notes, top-centre:** a confirmation of your own action ("Snapshot saved to disk", with Show in folder) and other notifications without buttons. Camera mode's note for a shot has a second line with the picture's size, and no link (decision 9.1). A note may carry one link to what it reports, never an answer. It fades after 6 seconds, at most two show, and notes never count on the bell.
- **"X is online" is one line in the stream** and nowhere else.
- **Modal alerts** (confirmations of your own click, purchases, upload failures) stay centred dialogs.
- **Camera mode** holds cards as a count and shows them after leaving. Nearby chat still shows there, as the stream (decision 9.2).
- Nothing takes focus; a press on a card keeps a field you are typing in. What a card took also stays in the classic notification well where it can, so nothing is lost if the new layer stops.

**Why.** Each place means one thing: notices and script questions top-right, your own action top-centre, words and requests bottom-left, in the Chat panel and the stream beside it. Sorting by type covers about 900 notifications without a hand-made list. The bell counts everything waiting because "N more" already shows the hidden count, so counting only those would show the same number twice; the total still tells the truth when the user has moved the cards (rule 8.8) or camera mode holds them (rule 9.5). Requests live in the Chat panel because they come from people and groups and are answered where those people are; the maintainer's build has them there, and one home is simpler than two. The list opens in the card column because a thing is shown in one place (rule 8.6); a dropdown under the bell would land over the top-centre note and beside the cards. The column keeps arrival order because a dialog usually answers the person's own click: they are about to press one of its buttons, and a card that arrives at that moment and shifts the dialog puts a different button under the pointer (rule 9.1). The pause before a gap closes, and the hold while the pointer is over the column, are the same protection for the items that follow.

**Cost.**

- Three places to look instead of one.
- With the Chat panel closed, a request shows only as a number on the chat chip. An offer is a click away, and a teleport offer can be missed.
- The chat chip's number mixes conversations and requests.
- Blocking the sender of an offer is two clicks (more, Block).
- The same item can show as a card and in the classic notification well.
- A tip that had buttons becomes a note without them; a form's "don't ask again" switches are not shown.
- The bell and "N more" show two different numbers at once (5 and 2 on board 2), and script dialogs wait without adding to the bell.
- A bell that does not drop down is not what people know from other software; its list appears at the end of the card column instead.
- The newest item is at the bottom of the column, not the top, and a column with a tall dialog first shows its cards lower on the screen.
- After an item closes, a gap stays in the column for a moment, and for as long as the pointer rests there.

**Before.** The first in-game test taught two things here: a script dialog can always be moved and closed, and a friend coming online is one line, in one place. Until this pass script dialogs always sat under the cards, and the snapshot note read "Snapshot saved to Pictures" in play and "Saved to disk" in camera mode. Until 2026-11-23 requests were cards top right, and the bell counted them. For a few hours that day they were split: in the Chat panel while it was open, top right at all other times.

---

## 5. Stand up and Stop flying

**Question.** How does someone who is sitting or flying get back to standing? The classic Stand / Stop flying button lives in the classic bottom bar, which the new interface hides. The first in-game test taught that someone sitting can always stand up.

**Considered.**

- **A. Leave it to the Menu** (Avatar, Sit / stand) and a key. Fails 1.1: sitting with no visible way up is a mistake people must be able to undo.
- **B. A pin.** Only useful while sitting, so it would be dead space the rest of the time.
- **C. A pill that appears exactly when the classic button would.**

**Chosen: C** (rules 1.1, 2.1, 8.1; board 1). A 28 dp pill at the bottom centre, 8 dp above the bottom pin bar: above its folded tab while the bar is folded, and above the bar while it is out, peeking or kept open. It rides on the bar's edge and moves with the bar's own motion, in the same time, so the bar never covers it, and nothing else moves it. While the first-login hint shows above the tab, the pill stands above the hint. With no bottom bar it sits 8 dp above the window's edge. Considered: one fixed place above where the bar comes out (until the owner's follow-up of 2026-11-23: it left a gap under the pill while the bar was folded). The pill says "Stand up" while sitting, "Stop flying" while flying. It runs the classic button's action, so RLVa's restriction on standing refuses as it does in classic, and the pill is greyed while it would. It hides in mouselook. Presses on it never reach the world.

**Why.** It is state the user must see (rule 1.1), in the home for a mode's primary action (rule 8.1).

**Cost.** One more thing on screen while sitting, which is most of a club evening.

---

## 6. Chat (the maintainer's; these rules as guidance)

Chat is the maintainer's to design and build. Boards 7a to 7c draw these rules onto the maintainer's layout, which already has a left column of round profile pictures with status dots and Nearby chat as an icon. Nothing here overrides the maintainer's choices; it says what the rules ask of chat and why.

**Question.** Dozens of conversations, 40 to 70 groups, noisy groups, a burst at login, a busy venue and the whole classic contacts list need a home, in a panel people keep open all evening.

**Considered.**

- A tab per conversation (classic).
- An icon rail with a pane.
- The list and conversation side by side (a wide dock, withdrawn).
- One column with tabs along the top.
- One small panel with a column of open chats (the form built).

**Guidance, as the rules apply it.**

- **6.1 One Chat panel.** Bottom-left, about a third of the window's width and two fifths of its height, floating, 48 dp above the bottom edge. Once opened it stays open until closed (rule 8.1). The classic conversations window never opens beside it in the new interface, from a saved layout or anywhere else (rule 8.6).
- **6.2 The column, collapsed by default** (the design owner's decision, 2026-11-22). Round profile pictures with status dots, group icons for groups. **Contacts is always the first row** and is on by default; it takes the place the first build gave to "New conversation" (+). Under it, while a request waits, is Requests (6.11); then Nearby chat as an icon, then the chats you have open. Group chatter never adds a row. By default the column is collapsed: each row shows its picture or icon alone, with its count on the picture's corner, and says its name and its mark in a tooltip on pointing (board 7a). Contacts and Nearby chat are icons only, so their tooltips are always there (rule 4.7). Clicking the column's handle, or dragging it past about 120 dp, expands the column to pictures and names (board 7b), and the width is remembered. Collapsed, the column is 47 dp; expanded, 170 dp of a panel about 427 dp wide. In the expanded column a name that does not fit is cut with an ellipsis (rule 3.4) and is shown whole on pointing and in the panel's header once the chat is open, so "Lantern Walk Volunteers" reads "Lantern Wa…" on board 7b, and that is expected. A friend's name, in the expanded column and in a row's tooltip, is blue, with the friend icon after it while Mark friends with an icon is on (decision 7). Considered: names by default, with pictures alone as the user's choice (this design until 2026-11-22); a wider expanded column, which no width settles, since a group name runs to 35 characters and a column wide enough for this one (about 240 dp) would leave the conversation under half the panel.
- **6.3 Contacts inside the Chat panel,** like the classic conversations window: a search field at the top, friends online first, then groups, then offline friends folded. This replaces "New conversation": starting a conversation is opening Contacts, filtering, and clicking a friend or group. Anyone who is not in your contacts comes from "Search all residents…", the last row.
- **6.4 Messages to you are counts, and a line in the stream that fades.** A message or a group mention is a count on its row, on its picture and on the chat chip in the status area, plus a sound. Where its type's new message action is the pop-up (by default IMs from friends and from others; group and conference chat are counts only), it is also one line in the stream over the world (6.6), never a toast: the IM's violet tint, its own hairline and an "IM" tag before the name, so it is never read as nearby chat. It fades with the stream's lines and holds while pointed at; a click opens its conversation, the name the person card, a right-click the person menu. No line while its conversation is on screen, in Do Not Disturb or while play is away, and the line goes once its conversation shows; it stays while the panel shows Nearby chat. Setting the action to No action leaves the counts alone, for a shared or streamed screen. Why: the design owner wanted a glimpse of the message, and the stream is where text already shows over the world and fades by itself, so it adds no new pattern and leaves the card column to what waits for an answer. Considered: a card, which waits for an answer where a glimpse should go by itself; the chat chip growing into a line, a pattern used nowhere else and out of sight at the top right. Cost: anyone looking at the screen reads the message. Violet is the hue the friend colour passed over as too close to accent blue at the size of a name; here it tints a whole line and carries a tag, so the hue is not the only mark. Before: until 2026-11-26 a message to you was never a line over the world unless a setting (never built) turned that on. The chat chip counts conversations that address you and requests that wait (6.11); group chatter cannot push it up.
- **6.5 Marks** (rules 6.1, 6.3): a count for someone writing to you, "@" and a count for a mention, a dot for group news, a crossed bell for a quiet group.
- **6.6 The stream is nearby chat** for when the panel is not showing it: what people and objects say nearby, emotes, and system lines such as "Second Life: X is online". It follows the Chat panel, so nearby chat shows where the person keeps chat: beside a panel on a side edge, on its inner edge and level with its bottom (to the right of the default panel, bottom-left); above a panel docked at the bottom or floating, below one docked at the top; and in the panel's place while the panel is closed (bottom-left by default). It is empty while the panel shows Nearby chat. It moves by its grip: while the stream is pointed at (and so paused), a grip, the 3 by 24 dp pill panels use, shows at its top edge; a drag puts the stream anywhere, and it stays there and stops following the panel. A right-click on the grip offers Follow the Chat panel, which puts it back beside the panel. "Reset the layout" does the same. Considered: dragging the lines themselves (a click on them already opens Nearby chat, and their names are handles). Lines fade after about 15 seconds. Pointing at it pauses it in place with a pill counting new lines; a click opens Nearby chat in the panel. The stream starts 48 dp above the bottom edge, as the Chat panel does: a peeking pin bar comes out beside its tab and its top edge reaches 44 dp, so it never touches either, and neither moves when the bar comes out (decision 2). In camera mode the stream shows too, with a line of its own for an answer (decision 9.2).
- **6.7 Chat colours.** The colours that have a classic chat colour setting are read from it (the same settings the classic interface uses): objects, system lines, and chat text, your own and other people's. So a person's colours carry over. Names (semibold in the text colour, a friend's too: the chat log does not mark friends) and emotes (green italic) have no classic setting and stay kit colours, as do links and status values. By default objects are amber with an icon, system lines grey, your own lines plain. This is the same vocabulary as every other surface (decision 11, rule 6.5). Considered: a new setting for every colour, names and emotes included.
- **6.8 Replying.** The nearby chat field's placeholder is "Message nearby", matching "Message <name>" in a conversation (rule 4.10): it names the field, where "Say something nearby" read like a sentence already typed, and like every placeholder it is drawn muted. `Enter` opens the line of the conversation the Chat panel shows, and with the panel closed it opens the panel on nearby chat (the design owner's decision, 2026-11-27; until then `Enter` always went to nearby chat). It never follows the last message, because sending a private reply to the room is the worst chat mistake: where it goes is always in sight, the line's placeholder ("Message nearby", "Message <name>") and the column's ring on the open conversation. A message to you is answered in the panel; `Tab` opens the newest chat that wrote to you.
- **6.9 Objects speak by default.** Vendors, greeters, games and "your item is ready" are real content. Only rapid repeats fold. A noisy object is muted from its own menu.
- **6.10 After login,** everything that arrived while offline is one stream line with one action, "Read them".
- **6.11 Requests** (the design owner's decision, 2026-11-23, narrowed 2026-11-24; decision 4). The requests from a person that wait for an answer live in the Chat panel (an object's are cards top right), whether it is open or not, and never top right. They are behind one row of the column, Requests, under Contacts and above Nearby chat: it is there whenever something waits (rule 2.10), with its count (rule 6.3) and the bell's icon, the same drawing as in the status area (rule 10.6). Its view lists the cards in the order they arrived, each with its own buttons, and it scrolls, so there is no "N more". A new request adds to the row's count and to the chat chip, and never opens the view or covers the conversation being read (rules 9.1, 9.8). Considered: the cards laid over the top of whatever the panel shows, which would push or cover the lines someone is reading.

**Why.** It separates needs that were in one pane: noticing (the stream), answering (the panel), knowing someone (cards, decision 7), finding someone (Contacts). Contacts in the panel was the clearest request of the first in-game test: testers preferred contacts built into the conversations window, as in classic, to opening People. The column is collapsed by default because it is compact, because it matches the column the maintainer built, and because it leaves the conversation most of the panel; a name is one point away, and the expanded column is there for whoever wants every name in view. Reading only the colours that have a classic setting carries over what people have already set, which is the point, and adds no option without a person to change it (rule 1.6).

**Cost.**

- A message to you is easy to miss with the panel closed.
- Replying from the stream is gone.
- No per-row time or preview in the column.
- Whether a conversation can leave the Chat panel for a panel of its own, and how that fits "one Chat panel", is the maintainer's call.
- The icons for Contacts and Nearby chat have to be learnt, and a new user points at a row to read whose it is. Both tooltips must always be there (rule 4.7).
- Expanded, the column leaves the conversation about half the panel, and long group names are cut; two groups that start alike can only be told apart by pointing or by widening the column.
- Rule 4.7 gains an exception that is a default, not a choice the user made, as pins are.
- Names and emotes cannot be recoloured in the new interface, since the classic settings have no colour for them.

**Before.** An earlier draft had the stream show messages to you, tabs along the top and a "Chats" list. Until the design owner's change of 2026-11-22 the nearby field said "Say something nearby". The first build had "New conversation" as the column's first row and a Contacts row that opened People. Until the design owner's decision of 2026-11-22 the column showed pictures and names by default, and narrowing it to pictures was the user's choice (boards 7a and 7b were the other way round).

---

## 7. People, the person card and friends

**Question.** How do people find, know and manage someone, and where does the classic contacts menu go?

**Considered.**

- **A. Buttons that appear on a chat line when it is pointed at** (an early draft). A Block button appeared on whatever line the pointer was over: harm one stray click away.
- **B. A toolbar on the selected line.**
- **C. A card on click, a menu on right-click, the same from every name** (rule 7.9).

**Chosen: C** (rules 7.9, 8.4, 8.9; boards 7c, 8, 9).

- **The person card:** round picture, name (a friend's blue, with the friend icon while Mark friends with an icon is on), user name and distance; Message, Profile, Offer teleport, Pay, and a more button; Add friend for someone who is not one. The more button holds the rest of the classic contact menu, with Remove friend, Block and Report as its last group.
- **The person menu** (right-click on any name or line): Message, Profile, Add friend, Offer teleport, More, Copy this line, then Block and Report as the last group. For a friend, **Permissions ›** stands between Profile and Offer teleport, in Add friend's place (the design owner and the maintainer, 2026-11-29; boards 7c, 8 and 9): three check rows, Can see when I'm online, Can find me on the map and Can edit my objects, ticked where granted, and under a line, muted, what they let you, the card's "They let you …" line. It is not shown for a stranger, for yourself, or while RLVa hides names. Before: the permissions were on the card only. Block is in the bad colour, as every action that destroys is (rule 6.5); Remove friend, for a friend, is too. Report is not.
- **Profile** (board 9b): a panel, floating by default, opened by Profile on the card or the menu. The top is the card grown up (picture, name, user name, birth date and age, partner) with the card's actions in its order, less Profile. Tabs: About, Picks, Groups, First life, Notes; no counts on them (rule 6.3). On a friend's page a Friendship block stands between the actions and the tabs: the card's three switches (Can see when I'm online, Can find me on the map, Can edit my objects) and, muted, what they let you (the maintainer's request, 2026-11-29); not on your own page, its preview, or a stranger's. Classifieds and the web feed stay in the classic profile, one link away in the more menu (rule 1.3). Copy sits after the user name on every profile: UUID, User name, Name, SLurl (secondlife:///app/agent/…/about) and Web profile link, each showing what it copies. Your own profile opens from Edit profile (the filled button on your own card), Menu, Me, Profile, and Ctrl+K; it is the same page and looks editable: every field is a visible field with its name above it and a placeholder when empty, and the picture has Change picture beside it. A changed field shows in the footer with Discard and Save, and closing with unsaved changes asks first. Preview as others shows your page read-only, exactly as anyone else sees it, under a bar with Back to editing. Considered: a separate edit window as in the classic profile (two pages to learn for one thing); fields that only look editable on pointing (editing would be hidden).
- **A friend's card** holds the three permissions as plain switches (Can see when I'm online, Can find me on the map, Can edit my objects) and one read-only line on what they allow you.
- **People is its own panel** (the maintainer's), floating top-left under the top bar by default (rule 8.1), with Nearby, Friends, Groups, Recent and Blocked. Considered for its home: docked right with Inventory and Settings, as tabs. It opens on **Nearby** the first time, then on the view you left. A door that names a view opens that view (rule 8.9): `Ctrl+A` opens Nearby, Friends opens Friends.
- **Friends are marked by an icon and a colour** (the design owner's decision, 2026-11-22), where people are listed or shown: People, Contacts, the Chat panel's conversations, cards and notes. The chat log and the stream do not mark friends (the owner's follow-up, 2026-11-22): there people read what is said, and a coloured name in every line is noise. The friend icon, a person with a tick in the boards' line style, follows the name, and the name is blue, the friend colour (decisions 11 and 18, rule 6.5). The icon says "Friend" on pointing, so the mark is never colour alone. Considered: the word "friend" beside the distance ("friend · 3 m", the earlier boards), which only People had room for and which read as one more caption. Changed on 2026-11-29: see the next point.
- **Friends: colour alone by default; the icon is an accessibility setting** (the design owner's decision, 2026-11-29). The person card on hover says Friend. The icon shows only while Mark friends with an icon (`SLFriendIcon`; Settings, Interface, General, Accessibility; off by default) is on, and then everywhere the colour is: People, Contacts, the Chat panel's conversations and their tooltips, cards, the profile and name tags. Why: the colour alone sets friends apart in a list, and the icon stays one setting away for anyone who cannot tell the colour apart. Cost: by default the colour is the only mark on the face of a list, an exception to rule 6.1 that the hover card's word covers. The boards draw the icon, as with the setting on.
- **Nearby lists everyone by distance** within each group, friends included; friends stand out by their colour (changed 2026-11-30: friends were listed first, which read as unsorted). The groups are by place: within chat range, on this parcel, in this region, in nearby regions, with marks after the name for speaking, typing and your notes (decision 19; boards 9 and 19).
- **The classic People window is in the panel's menu,** as for Inventory (decision 3.1): "Open the classic People window" is the last row of the "where it lives" menu, under a line, and nothing on the panel's face links to classic (the design owner's follow-up, 2026-11-22; rule 1.3). People's face is its list, and the link took a row from it.
- After Block or Remove friend, a note top-centre says what happened and offers Undo (not built yet).

**Why.** A click and a right-click mean the same everywhere, and nothing harmful appears on a face or because the pointer is over something. The classic friends list's permission columns become switches on the card, where they are read. People floats top-left so it opens beside the person card and does not compete with Inventory and Settings for the right edge; it is what was built. A friend is who people look for in a list, so the mark goes with the name wherever people are listed or shown; an icon and a colour fit where a word does not.

**Cost.**

- Block is two deliberate steps instead of one.
- Permissions are one click deeper than a column of icons.
- Every name click in People opens the card, which some will find too eager.
- Floating, People lies over the world, and it shares the left side with the Chat panel.
- One more icon and one more colour to learn. The icon adds about 17 dp after a friend's name, so less of the name fits in a narrow row before the ellipsis.
- Friends aren't pulled to the top: to find one in a crowd you look for the friend colour, or use the Friends view.

**Before.** An earlier draft made People a set of views of the Chat panel. The maintainer built People as its own panel, and the first in-game test put Contacts into the Chat panel instead. The first in-game test taught that a door opens what it names (rule 8.9). Until the design owner's decision of 2026-11-22 Nearby was sorted by distance alone and marked friends in words ("friend · 3 m"), and nothing else marked a friend. From 2026-11-22 to 2026-11-29 the friend icon always followed a friend's name.

---

## 8. Settings

**Question.** Settings holds every setting that classic Preferences has: about 650 settings and 60 buttons, on 18 tabs and three sub-windows. The maintainer built it as a window of sections and tabs, the way games lay out their settings, generated from the classic files, with live costs on Graphics, a Performance page and the debug settings. It works, and it read as odd: rows without labels, classic labels with colons, tabs of 70 to 200 rows, controls that are not the kit's, a search that listed one letter per result. Do we keep that structure, or the design of boards 10 to 10d before it (a docked panel, a root list, short section pages and Advanced)? And what has to change for it to belong to the rest of the new interface?

**Considered.**

- **A. The earlier design** (a docked panel of twelve sections; each opens a hand-made page of at most seven rows, then one Advanced row to the generated rest). Short pages, three levels deep, and a rebuild of what already works.
- **B. The maintainer's Settings as it is.** Everything is there; it reads as classic Preferences in a new font.
- **C. The maintainer's structure kept, and everything wrong or odd about it fixed** to the kit, the rules and table 8.1.

**Chosen: C** (the design owner's decision, 2026-11-28: "go off Sky's one, which is more standard game settings, but fix everything wrong or odd about it, to bring it in theme with the rest of our rework"; boards 10 to 10f; rules 1.5, 1.7, 4.1, 4.5, 5.3, 5.4, 5.5, 6.1, 6.5, 8.4).

- **A game-style settings window.** Settings opens as a window over the world, as large as the screen allows up to 1280 by 860&nbsp;dp, from the first row of the Menu, `Ctrl+P` and the command surface. The header holds the title, the search field, the Changed filter with its count, More and Close. On the left is the list of sections, each with its 16 dp line icon from the kit's set in the muted colour before its name, the selected row's icon in the text colour (the design owner, 2026-11-29; until then the names stood alone); a section opens on its first tab; a tab is a page of cards, each with its title in the card, in two columns where the window is wide (board 10).
- **Cancel, Apply, OK.** A change shows at once, so it can be seen, but it is kept only by Apply or OK. Apply is greyed until something differs from what was last applied, and the footer says how many changes wait. Cancel, Close and `Esc` put back everything since the last Apply, without asking. OK applies and closes. This is the convention of game settings, and the one the maintainer built.
- **Eleven sections, then four pages that are not settings.** Graphics, Sound and voice, Chat and people, Camera and movement, Controls, Combat, VR, Privacy and safety, Building and uploads, Interface, Network and updates. Under a line: Performance (the live graphs, the GPU time by pass and auto tuning), Debug settings (every setting by name, with its own filter, always in the list), Report a problem and About Slipstream. They stay in Settings because that is where people look for them, and they stay apart because none of them is a preference. Changed in the header filters every section to the changed settings and shows their count. Section names are sentence case with "and" for "&" (rule 4.5).
- **What moved** (table 8.1): name tags to Interface; the away timeout, Do Not Disturb response, Autoresponse and Reject to one tab, Chat and people, Away and replies; Key bindings and Game controllers to Controls; Combat to its own section; Graphics' VR tab and Privacy's Safety tab to VR; RLVa to Privacy and safety's first tab; UI size, HUD scale and the other interface rows of the classic Advanced tab to Interface; updates, caches and back-up to Network and updates. A tab of more than about 40 rows is split by its classic headings: Camera becomes Camera, Mouse and clicks, Movement and Camera position (board 10f); Conversation layout becomes Conversations and Chat bar; Game controllers becomes Modes and Mappings. Alerts keeps its classic headings, and its grid stays a grid (board 10e).
- **Every row is labelled, in plain words.** A row's label is the classic one in sentence case without its trailing colon (rule 4.5), or plain words where the classic one fails rule 4.1 or was made from a setting's name. A classic grid's switches have no label of their own (their names are the grid's headings), so a grid is drawn as a table with its headings (Alerts' New messages), never as a column of nameless switches. No row renders without a label; a check fails the build if one would.
- **Rows in the kit's controls.** One line, the name on the left and the control on the right. A switch is the kit's switch; a choice of two to four short words is a segmented control; a long choice is a dropdown, which opens its list under itself; a value with a range is a slider, 108&nbsp;dp, with its value before it; an exact amount is a stepper; a colour is its swatch; a sound is its name with Play and a switch (board 10d). Every control ends on one right edge. A row kept for this account only says so on its second line.
- **Changes and actions.** A value changed from its default has a dot before its label; with the pointer or focus on the row the dot is the reset arrow, whose tooltip names the default (rule 6.1). An action is a button in its row, with an ellipsis when it opens a window or asks first ("Spell checking...", "Delete transcripts..."). A button that destroys has its label in the bad colour and asks first (rules 6.5, 8.4).
- **Graphics leads with quality and live costs** (board 10b). A card above the tabs holds Quality and speed (seven stops, four named), Preset, and the Live costs switch. A feature heads the rows it governs: name, cost, a chevron that shows its own rows, switch. A cost is GPU time over the last second, in the frame rate's band colours; a feature that is off says "off". A setting held back to save memory says so on its second line, in the warning colour.
- **Search lists the matching settings, best first** (board 10c). Typing replaces the page with one card of results: the label with the match semibold, and its place (section, tab, card) under it. A result's control works in the result, under the same Apply; a click away from it opens its tab with the row marked. A word matches the start of a word in the label, the card's heading, the tooltip, a list's choices or the setting's name, never the section's name; a short synonym table adds the words people use (walk for move, tp for teleport, colour for color). Results rank a label hit first. The debug settings are not in these results; the Debug settings page has its own filter and the command surface finds them by name.
- **The toolbar.** The search field and the Changed filter. Scope (all, this account) is in More, with Open classic Preferences and Reset every setting, in red. Live costs is a switch on Graphics' quality card, where the costs are. A long tab's paging shows only when there is a second page.

**Why.** The maintainer's structure is the one players already know from games: sections down the side, tabs across, Cancel, Apply and OK at the foot, everything one or two clicks away, and a search. The fixes bring it to the kit (its controls, colours and type) without bringing in the drill-down pages and instant apply of the panels: a first redraw of these boards did, and the design owner turned it back the same day. It holds all 650 settings without a third level, and it is built. What made it read as odd was not its shape but its rows: nameless switches, classic wording, controls that are not the kit's, tabs nobody can scan, a search that did not find things. Fixing those keeps what works and makes it look and behave like every other surface of the new interface.

**Cost.**

- Tabs are still long in places (UI sounds, Mappings): cards by kind and two columns make them scannable, not short.
- A window of sections and tabs is a second shape for a large surface beside the docked panel (decision 3); Settings may still be docked by its user (rule 2.3), at the cost of its second column.
- The split tabs and moved rows (table 8.1) are hand-kept in the index, and each new classic row needs a tab.
- Performance, Debug settings, Report a problem and About sit in Settings though they are not preferences.
- Live costs measure work, not what turning a feature off would save; the footnote says what they are.
- A synonym table needs upkeep.
- Apply means a change can be lost by closing the window; that is the convention people expect here, and Cancel, Close and `Esc` say plainly that they put things back.

**Before.** Boards 10 to 10d drew a different Settings, the design until the design owner's decision of 2026-11-28: a panel docked on the right; a root of twelve sections and Changed settings; each section a hand-made page of at most seven rows with one Advanced row to the generated rest, three levels deep for Graphics; Debug not in Settings. Before that it had folding sections with counts (option E) and "Show in Preferences" rows. The maintainer had meanwhile built Settings as a window of sections and tabs; the design owner chose to keep that and fix it, and the boards were redrawn from it.

### 8.1 Where each classic Preferences tab went

The evidence that nothing is lost, read from the classic layout files (`floater_preferences*.xml` and the 28 `panel_preferences_*.xml`). Every classic control has a row (the catalog check fails on one without); eight second placements of the same Graphics setting are hidden on purpose.

| Classic Preferences                                  | Settings section        | Tab, card                                                                                   |
| ---------------------------------------------------- | ----------------------- | ------------------------------------------------------------------------------------------- |
| General: Language                                    | Interface               | General                                                                                     |
| General: content rating                              | Privacy and safety      | Privacy                                                                                     |
| General: favourites, inventory search, the clock     | Interface               | General                                                                                     |
| General: Name tags, display names                    | Interface               | Name tags                                                                                   |
| General: Pressing letter keys                        | Controls                | Keyboard                                                                                    |
| General: Away timeout, Do Not Disturb response       | Chat and people         | Away and replies                                                                            |
| Graphics, and Advanced Graphics Preferences (8 tabs) | Graphics                | The quality card; Rendering, Display, Avatars, Effects, World detail                        |
| Graphics: Water effects, Automatic adjustments, Exceptions | Graphics          | Action rows in Display and Avatars                                                          |
| Sound & Media, General                               | Sound and voice         | Sound (Mixer, Media, Devices), Voice, Spatial audio                                         |
| Sound & Media, UI Sounds                             | Sound and voice         | UI sounds: one row per sound, on cards by kind                                              |
| Chat, General, Chat Windows                          | Chat and people         | Conversations                                                                               |
| Chat, Chat Bar                                       | Chat and people         | Chat bar                                                                                    |
| Chat, Groups, Images, Commands                       | Chat and people         | Groups, Images, Commands                                                                    |
| Chat, Alerts; Notifications                          | Chat and people         | Alerts: New messages as a grid with headings, then the classic headings; Tell me, Pop-ups   |
| Chat, Autoresponse; Chat, Reject                     | Chat and people         | Away and replies                                                                            |
| Move & View                                          | Camera and movement     | Camera, Mouse and clicks (single and double click on land), Movement                        |
| The camera's advanced window (sub-window)            | Camera and movement     | Camera position                                                                             |
| Move & View: Other Devices; Controls; Game Controllers | Controls              | Keyboard, Key bindings, Game controllers (Modes, Mappings)                                  |
| Combat (ADS, Reticle, Kill Feed, Hit Marker, Pings)  | Combat                  | The same five cards                                                                         |
| Safety; Graphics' VR rows                            | VR                      | Comfort, Moving and turning, Your view                                                      |
| Privacy (General, Look At, Discord, RLVa)            | Privacy and safety      | Privacy, Look at, Discord, RLVa; Block list opens People on Blocked                         |
| Privacy, Usage statistics                            | Report a problem        | Usage statistics                                                                            |
| Building, Uploads                                    | Building and uploads    | New prims, New scripts, Selection, Upload folders                                           |
| Colors, General; Skins                               | Interface               | Colours, Skins and fonts                                                                    |
| Colors, Chat                                         | Chat and people         | Conversations, Colours card                                                                 |
| Setup; the proxy window                              | Network and updates     | Connection, Proxy, Updates                                                                  |
| Advanced: caches, back up and restore, grids         | Network and updates     | Cache, Back up and restore, Login and grids                                                 |
| Advanced: UI size, HUD scale, tips, hover text, menus, renderer | Interface    | Size and tips, Menus and renderer                                                           |
| Advanced: Default Creation Permissions               | Building and uploads    | New prims (an action row)                                                                   |
| Performance floater, Statistics, Lag meter           | Performance             | The page of graphs, GPU time by pass, auto tuning                                           |
| Debug Settings                                       | Debug settings          | Every setting by name, with its own filter                                                  |

Where classic has no heading for a set of rows, the card's name is new and in sentence case; the others keep the classic heading, in sentence case with "and" for "&".

### 8.2 Settings kept outside Preferences: Photo Studio, Quick Preferences and presets

**Question.** Classic keeps settings in three more places: Photo Studio (273 settings, 57 of them also in Preferences), Quick Preferences (17 settings, 15 of them also in Preferences) and the preset lists behind two status area buttons. Which of these are surfaces of their own, and who owns a setting that shows in two places?

**Considered.**

- **A. Everything into Settings.** Photo Studio's 216 own settings (lens, bokeh, grading, tone curve, effects) would more than double Graphics, and they are worked with the picture in view, saved as Looks and undone step by step.
- **B. Leave each where it is** (classic today). The same slider sits in three windows and none is its home.
- **C. One owner for each setting, found by one test.** Another surface may show the setting, as the same component, and names the home.

**Chosen: C** (the design owner's direction, 2026-11-22; rules 1.3, 1.5; decisions 9 and 10).

- **The test.** A setting that classic Preferences has belongs to Settings. A setting that only a tool has belongs to that tool. A saved set of values (a graphics preset, a camera preset, a Look) belongs to the surface that owns its values.
- **Photo Studio is a tool, a surface of its own.** You work in it with the picture in view. It has Looks, undo and a history, and its own find (decision 9; a workbench in the sense of decision 10). It keeps the 216 settings only it has: Lens, Look, Sky and time, Effects, Scopes, and the parts of Scene and Camera that Preferences never had. They are not in Settings. The command surface finds them, with the path Photo Studio › its section. Scopes is a pane of Photo Studio, and its two settings are Photo Studio's.
- **The 57 settings it shares belong to Settings.** 48 are in Graphics (shadows, reflections, mirrors, anti-aliasing, level of detail, exposure, tone mapping, bloom and the depth of field switch). 9 more are in Movement and camera (view angle, zoom time, camera offset, smoothing, mouse sensitivity and the camera's behaviour). Photo Studio still shows them, because a photographer needs them next to the lens: the same component, with the same dot and Reset, and each Photo Studio section that holds borrowed rows ends with a link that names their home ("Graphics settings", "Movement and camera settings") and opens Settings at that card. A Look saves and restores them as a graphics preset does, and the row in Settings then shows its dot.
- **Quick Preferences is not rebuilt.** 15 of its 17 settings are in Preferences, so it is a duplicate kept for habit, and it stays in the classic interface (rule 1.3). Its job, a few settings one click away, is done in the new interface by the status area's graphics presets button (below), by the command surface, which changes a setting in place, and by pinning. Its two own settings get a home: "Hover height moves the camera", with Hover height itself, in Movement and camera, and "Keep this sky and water next time I log in" in Graphics, under Advanced with Lighting and atmosphere. In the new interface the Quick Preferences command opens the graphics presets button's popover.
- **Presets.** A graphics preset is a saved set of Graphics values, and a camera preset is a saved camera position. Settings owns both: Preset is on the quality card above Graphics' tabs, and Camera preset leads the tab Camera position of Camera and movement. The two status area buttons are switchers for use during play. Graphics presets opens a popover with the rows of the Graphics page, the same components as in Settings, and ends with the link "Graphics settings". Camera presets lists the views (Rear, Front, Side) and the saved presets and ends with "Camera position settings". The Photo Studio rail's Camera presets section shows the same list.

**Why.** One owner means one answer to "where do I change this", and the test needs no judgement: it is read from the classic files. Photo Studio stays a tool because its settings are a picture's look, not a preference: they are tried, compared and saved under a name, and Settings has no undo and no Looks. The shared settings go to Settings because the owner's decision is that Settings holds everything Preferences has, and a second home in Photo Studio would break it. Quick Preferences was a second copy made because Preferences was slow to reach; the command surface and the popover are faster.

**Cost.**

- Tone mapping, bloom and exposure have their home in Settings though most people tune them in Photo Studio. The link at the foot of a Photo Studio section is the only sign of it there.
- A Look changes rows of Settings, so a dot can appear in Graphics that the person did not set by hand.
- People who use Quick Preferences lose its window in the new interface: name tags, hover text and the shooter camera are in the command surface or pinned, not in the popover.
- The graphics presets popover grows from a list of presets to seven rows.
- The index has to mark the 57 shared settings, so that Photo Studio draws them as borrowed.

**Before.** Classic has no owner for a shared setting: Preferences, Photo Studio and Quick Preferences each draw their own control. Until this pass the design said nothing about Photo Studio's settings, Quick Preferences or who owns a preset.

---

## 9. Camera mode

**Question.** A photo mode whose mouse, wheel and keys mean what they mean in play, with balanced controls and a way to clear the frame.

**Considered.**

- **A. The mapping before this design.** Left click focuses; right click does nothing unless a setting is on; the shutter is a key or the on-screen button.
- **B. Left click shoots, right click focuses.** Every stray click is a photo, and some destinations cost L$ or publish.
- **C. Left acts on what is under the pointer, right is the menu and the view,** as in play, narrowed to the camera.

**Chosen: C** (rules 3.6, 6.4, 7.5 to 7.12; boards 11 and 11b). Camera mode is as built and shipped (#1572). Moving it onto the kit swapped literal values for kit tokens with no visible change. Board 11 is drawn from the built document (`sscameraview.cpp`) with the kit's values; where the two still differ is in the engineering notes. Four decisions of 2026-11-23 add to it, each with its own options below: the file size after a shot (9.1), chat (9.2), panels (9.3) and lighting (9.4). They are drawn on boards 11 and 11b and are not built yet.

- **Mouse:** a click focuses there; a double-click or `Enter` shoots; holding the on-screen shutter focuses and letting go shoots (the half-press); a right-click opens quick settings at the pointer; right-drag turns the view (the avatar never turns); middle is voice.
- **The wheel over the picture always moves the camera,** as in play. A value turns when the pointer is on it, or with `Shift` (exposure) and `Ctrl` (zoom).
- **Keys:** `B` focus, `L` lock focus, `V` depth preview, `Q` quick settings, `R` review, `H` hide or show the camera bar, `T` the chat line (decision 9.2), `F1` the help card (mouse and keys). A mode owns its keys (rule 7.10); one press is one action (rule 7.11).
- **The camera bar:** `[Leave] [Save to disk] (shutter) [1920 × 1080 · PNG] [Controls]`, mirrored fixed widths (104 and 168 dp), the shutter on the centre line, 58 dp tall. Hidden or shown is a state set with `H` or the handle under it, never a timer.
- **The viewfinder,** with Controls open: the grid; the level, the horizon through the centre in two halves, green while the camera is level, with a pill beside it giving the pitch in words ("Looking down 4.2°") until the camera looks straight ahead; the tilt, an arc at the frame's right from -40° to +40°, a dot every 10°, a knob at the camera's roll (green when level) and a "Tilt 0°" pill beside the knob: on its right, or, when the Photo Studio rail is there, on its left under the pitch pill, so the rail never covers it. The arc takes a drag or a click along it, the wheel over it turns half a degree, a double-click levels. Corner marks frame the shot, and what sits in a corner (the Menu button, the help button and its pills, the chips, the thumbnails) sits 36 dp in, inside the mark, never on it; the AF point turns heavier and says AF-L under it while focus is locked. Considered (an earlier build): a knob on the end of the level line, too hard to hit.
- **Controls** opens the value strip: every value with its unit and its name in plain words (a locked focus reads "locked 4.2 m"). Toggles that are easy to forget show as pills beside the help button (rule 6.4). Each value steps back as well as forward and resets (rule 7.12). For eight seconds after Controls opens, the hint row says what the wheel does now: move in or out, `Shift` exposure, `Ctrl` zoom, over a value that value.
- **Destinations:** Save to disk (default), Save to inventory, Share to my profile feed, Send by e-mail. Those that cost or publish ask on a card. "Open classic snapshot window" is the last row.
- After a shot, a note top-centre in two lines: "Snapshot saved to disk", the words of the note in play (decision 4), and under them the picture's size in pixels and on disk (decision 9.1). It has no Show in folder. It sits level with the row of buttons along the top of the frame (the Menu button, the help button and its pills, the chips), its centre on theirs; the session's shots wait as thumbnails at the bottom left, and the review card opens from a thumbnail or `R`, never by itself.
- **Photo Studio** is a rail, opened by its chip: docked on the right by default, moved to the left by its dock button, with the sections Look, Sky and time, Lighting (decision 9.4), Haze, Effects, Scene and Camera presets, and "Open Photo Studio…" for the full window at the bottom, which leaves camera mode (decision 9.3). It stops above the strip and the hints when they would run under it. Photo Studio is a tool with settings of its own; which are its own and which belong to Settings is in decision 8.2.
- **Video Studio** is a button in the rail's Camera presets section, under the view presets (Rear, Front, Side) and above the saved camera setups. It leaves camera mode and opens Video Studio's track panel; one overlay shows at a time. Its menu key (`Ctrl+Shift+V`, World › Video Studio) also works in camera mode.
- **The flash chip** sits with Grid, Level and tilt and Photo Studio: the built bolt, struck through when off, with the word "Flash" after it. It is on by default (the white flash over the frame when a shot is taken; never in the picture). Selected is tint and semibold, as for Level and tilt (rules 4.7, 6.1). Considered: moving it into quick settings, and keeping it an icon and adding it to rule 4.7.

**Why.** The buttons keep their meaning from play (rule 7.8): left acts on what is under the pointer, which in a camera is "focus there"; right opens the menu for the current context, which is the camera's quick settings. A shot needs intent, and a double-click is deliberate without a trip to the button. The wheel does what it does in play (rule 7.5): an earlier version turned the marked value while Controls was open, and in testing people could not tell what the wheel would do. The flash chip gets a word because only the buttons on rule 4.7's list may be an icon alone, and a selected chip is shown by tint and semibold (rule 6.1), not by an accent border.

**Cost.**

- One more gesture to teach (double-click).
- The value strip is wider than the camera bar.
- Fixed button widths need checking in longer languages.
- The labelled flash chip is wider than the icon, on a row that already holds three chips.
- Video Studio is two clicks into camera mode (the Photo Studio chip, then the button) unless its key is known.

**Before.** The first build drew the flash chip as an icon alone, with an accent border when on; board 11 left it out. Until 2026-11-22 board 11 drew the level as a line with a knob on its end, no tilt arc, no pitch pill, no corner marks, the flash chip as a word and off, Photo Studio closed, and the hints for Controls closed while Controls was open. Until this pass the board kept two strings as built: "Grid: Thirds" and the note "Saved to disk". Until the build fixed them, also on 2026-11-22, the chips sat on the frame's top-right corner mark and the rail covered the tilt pill; board 11 drew both, and no thumbnails. Until the decisions of 2026-11-23 (9.1 to 9.3) the note was one line with Show in folder, camera mode showed no chat and opened no panel, the top left began with the help button, and board 11 was titled "Camera mode, as built".

### 9.1 The file size after a shot

**Question.** A photographer who uploads has a size limit to stay under (4 MB on one site), and learns a picture's size only by leaving camera mode and looking in a file manager.

**Considered.**

- **A. The size in the note and the review card, and nothing more.** The number is there, and has to be read and compared after every shot.
- **B. A fixed warning above 4 MB.** 4 MB is one site's limit. Others take 8, 10 or 25 MB, and most shots are kept, not uploaded, so the warning would be wrong for most people most of the time.
- **C. The size wherever a shot is shown, and a limit the person sets, off by default.**

**Chosen: C** (the design owner's decision, 2026-11-23; rules 1.6, 3.6, 6.1, 7.12, 9.2; boards 11 and 11b).

- **The note is two lines** (the owner's change): "Snapshot saved to disk", and under it, in caption size, "1920 × 1080 · 2.8 MB". Two lines keep it narrow enough to stay level with the row of buttons along the top of the frame at 1280 dp. Considered: one line, which is about 450 dp wide, would run under the Grid chip and would have to sit a row lower.
- **No Show in folder in camera mode's note.** It is on the review card and in a thumbnail's right-click menu. The note in play keeps it (decision 4), because play has no review card.
- **The review card** gives pixels, file type and size on one line under the title: "1920 × 1080 · PNG · 2.8 MB". The build has pixels and type beside the title; with the size, that line no longer fits there for a large picture.
- **A thumbnail** says its time and its sizes in its tooltip.
- **Units:** MB with one decimal, KB under 1 MB; 1 MB is 1,024 × 1,024 bytes, as a file manager counts. The number is rounded up, so 4.01 MB reads "4.1 MB" and a shown size never hides an overshoot.
- **The limit is "Warn above",** one row in the menu of the size and file type button on the camera bar, off by default, stepping forward and back through Off, 1, 2, 4, 8, 10, 16 and 25 MB.
- **Over the limit,** the note's tick becomes a warning sign and its second line ends "over your 4 MB limit" in semibold; the review card gains the line "Over your 4 MB limit"; the thumbnail carries the sign on its corner and the words in its tooltip. The picture is saved exactly as taken. The viewer never shrinks or re-saves it.
- **Save to disk only.** Inventory, the profile feed and e-mail make no file on disk; their notes stay one line and the limit does not apply.

**Why.** The size is known the moment the file is written, and the note and the card are where a photographer already looks after a shot. Always showing it answers the request with no setting. The limit turns a number to read into a mark to notice for the person who has a limit, and it is off for everyone else: a person who would change it and a default that is right for the rest (rule 1.6). The warning is a sign and words, never a colour alone (rule 6.1). Saving the picture untouched keeps the viewer out of the person's work: they change the size or the file type and shoot again.

**Cost.**

- The note is taller than the row it sits level with, 41 dp against 22.
- Camera mode's note and play's now differ: two lines without a link here, one line with Show in folder there.
- One more setting, and one more row in a short menu.
- The steps are a guess at common upload limits.
- The warning sign is a new icon for the set (rule 10.6).

**Before.** Until 2026-11-23 no size was shown anywhere, and the note was one line with Show in folder in both modes (decision 13).

### 9.2 Chat in camera mode

**Question.** Camera mode hides the interface, so for as long as a shot takes to set up, a photographer can neither read what is said nearby nor answer. `Enter` opens the chat line in play and takes the shot here (rule 7.3), so one key cannot do both.

**Considered.**

- **A. The stream, and a key for one line.**
- **B. A Chat chip beside Grid and Flash that opens a strip:** the last nearby lines, which stay, and a field that keeps the caret after sending. The frame is clear until asked, and the mouse alone is enough. But it is a new kind of surface that is neither the stream nor the Chat panel (rules 8.6, 11.2), and for as long as it is open `Enter` means send or shoot depending on where the caret is.
- **C. The Chat panel itself over camera mode.** It does everything, messages to you included. It is large, it is the maintainer's panel, and it needs the work of decision 9.3 first.
- **`Ctrl+Enter` or the slash key to open the line.** `Ctrl+Enter` is shout inside a chat field, and a missed `Ctrl` takes a shot. The slash key needs `Shift` on many keyboards and means "start a gesture" in classic.

**Chosen: A, with `T`** (the design owner's decision, 2026-11-23; rules 2.1, 2.6, 2.7, 7.2 to 7.4, 7.10, 7.11, 9.5; boards 11 and 11b). C follows through decision 9.3 when the maintainer's chat is ready.

- **Nearby chat shows as the stream** of decision 6.6: the same lines as in play, fading after about 15 seconds, paused while pointed at. In camera mode it sits bottom-left, 36 dp in, above the thumbnails, and above the value strip and its hint row while Controls is open. It moves to the right when Photo Studio is docked on the left.
- **`T` opens the chat line,** one field under the stream, "Message nearby" (rule 4.10). A click on the stream opens it too. The line has a slot of its own, 36 dp high, so the lines above it do not move when it opens.
- **While the line is open every key types** (rules 7.2, 7.10): the camera's letters are letters and the movement keys do not walk. The line shows an accent border and its caret, and names its two keys at its right end (rule 7.4).
- **`Enter` sends and closes the line.** The keys are the camera's again at once, and that `Enter` never reaches the shutter (rule 7.11). `Esc` closes the line and keeps what was typed; so does a click on the picture, which focuses there as always.
- **`H` hides the stream and the line** with the camera bar, and brings them back.
- **`T` is a camera command** like the others: it is in the list of keys, it can be rebound, and the `F1` card and the entering hint name it.
- **Messages to you stay a count,** the unread pill beside the help button (rule 9.5), until the Chat panel can open here.

**Why.** Reading costs nothing: the lines are never in a photo, they fade, and with nobody talking the frame is as clear as before. One line is enough for what is said during a shoot ("hold still"), and a line that closes itself leaves no typing state behind, so `Enter` is the shutter in every state but one, and that one lasts a single message. `T` is free in camera mode and in the classic bindings, is a letter like the mode's other keys, and sits in the same place on every keyboard layout. All of it lives in camera mode's own overlay, so it also works with the classic interface.

**Cost.**

- Nearby chat only. A message to you cannot be read or answered until the Chat panel joins the list of decision 9.3.
- One line at a time, `T` again for each. That is slow for a long talk.
- Lines cross the lower left of the frame while people talk.
- A name in the stream is not a handle here (rule 7.9): the person card is interface the mode hides.
- No scrolling back; a line that has faded is in the Chat panel after leaving.
- One more key to learn.

**Before.** Until 2026-11-23 camera mode showed no chat, and the only sign of anything said was the unread count.

### 9.3 Panels in camera mode

**Question.** Changing an outfit or a prop means leaving camera mode for Inventory and losing the framing. The same goes for the Chat panel and the full Photo Studio window.

**Considered.**

- **A. A short list of panels, from camera mode's own Menu.**
- **B. Every panel, through the full Menu and `Ctrl+K`.** Nothing is left out and there is no list to keep. But most rows of the Menu still open classic windows (rule 11.4), which cannot draw while the mode hides the classic layer, so the Menu would be mostly greyed. Panels that use clicks on the world, such as the Edit window, fight click to focus. Every panel would have to be checked over a mode that owns the mouse, the wheel and the letter keys, and camera mode would stop being a mode.
- **C. The full Photo Studio window over camera mode.** It is a classic window, 880 by 700 dp by default, nearly the size of a 1280 by 720 frame.
- **D. Photo Studio in the Menu as well:** one row for the rail and one for the full window (drawn first). The rail already opens from its chip, and the full window from the rail's last row, so each row was a second door one click from the first.

**Chosen: A, Inventory first** (the design owner's decision, 2026-11-23; rules 1.2, 2.3, 2.7, 2.8, 4.7, 6.2, 7.10, 7.13, 8.8, 11.3; board 11b).

- **The Menu button** (the hamburger icon, rule 4.7) sits where it sits in play: far top-left, 36 dp in, before the help button. In camera mode it opens a short Menu that holds the panels that work over the camera and nothing else. Photo Studio is not on it: the rail opens from its chip and the full window from the rail's last row, so each has one place. The list is generated from the commands marked as usable in camera mode (rule 11.3).
- **Inventory is the first panel on the list.** The Chat panel joins it when the maintainer's chat is ready (decision 6); its key here is chosen then. A panel joins once it has been checked over camera mode, one at a time.
- **A listed panel keeps its key from play** (`Ctrl+I` for Inventory). Every other shortcut that would open something the mode hides still does nothing (rule 7.10).
- **Panels float, inside the band the rail keeps to:** under the top row of buttons and above the value strip, or above the camera bar while Controls is closed. A drag stops at the band's edges, so no panel covers the top row, the frame's corner marks, the thumbnails, the strip or the shutter. Docking is greyed here, with its reason (rule 6.2).
- **Default homes:** Inventory on the side the rail is not on. The stream keeps clear of a panel on its side by moving to the panel's inner edge, as it does beside the Chat panel in play (decision 6.6). Camera mode remembers a place for each panel, apart from its place in play, and leaving puts play's layout back (rule 2.8).
- **Mouse and keys:** a press on a panel is the panel's (rule 7.13); a press on the picture focuses, as before. A field in a panel owns the keyboard while it has the caret, as the chat line does. `Esc` goes field, panel, mode (rule 2.7).
- **The full Photo Studio window stays outside camera mode.** In camera mode the rail is Photo Studio. What people open the full window for and do not find in the rail is added to the rail's sections; Lighting is the first (decision 9.4). "Open Photo Studio…", the rail's last row, opens the full window, leaves camera mode and says so on pointing.
- **Nothing drawn over the frame is in a photo,** a panel included, as rule 10.5 says of the marks.

**Why.** A photographer needs two or three panels, not every window. A list can be checked panel by panel, and it only ever holds panels that work. The Menu is where it is in play, so nothing new has to be found, and it is short because most of the full Menu cannot apply here (rule 2.10). The band keeps every camera control reachable whatever the person does with a panel. Photo Studio's full window would cover the picture it is there to adjust.

**Cost.**

- A list to keep, and a judgement each time about what joins it.
- A Menu of one row until the Chat panel joins.
- One more button in the top-left corner, at rest.
- Two remembered places for each listed panel.
- Only with the new interface: the classic interface has no kit panels to show.
- The full Photo Studio window is still a step out of the mode, and what the rail lacks is not listed yet.
- Dragging an item from Inventory onto the picture is not decided: a click on the world means focus here.

**Before.** Until 2026-11-23 camera mode opened nothing but its own rail, popovers and cards, and every panel's shortcut did nothing. The Menu as first drawn, the same day, also had rows for Photo Studio and for its full window.

### 9.4 Lighting in the Photo Studio rail

**Question.** A photographer lights a shot by hand: where the sun stands, its colour, the ambient light. That is the classic Personal Lighting window, and camera mode cannot show it. Photo Studio's Sky and time has only the time of day and its presets, the freeze, the cloud pause and the sky effects.

**Considered.**

- **A. The Personal Lighting window as a panel over camera mode** (decision 9.3). It is a classic window, and the mode hides the classic layer as a whole, so it cannot draw there.
- **B. A row in camera mode's Menu that opens the classic window.** It would leave camera mode, and the framing with it.
- **C. Its controls folded into Sky and time.** One section of about thirty rows, with two different jobs in it.
- **D. A section of its own in the rail, Lighting.**

**Chosen: D** (the design owner's decision, 2026-11-23; rules 1.5, 4.5, 6.1, 7.12, 8.6, 11.7; board 11).

- **Lighting is the third section of the rail,** right after Sky and time.
- **Its controls are those of the classic Personal Lighting window,** as rows of the kit, with the classic labels in sentence case (rule 4.5):
  - five colours, each a swatch that opens a colour popover: Ambient, Blue horizon, Blue density, Sun colour, Cloud colour;
  - Brightness (the window's scene gamma, up to 20) and Reflection probe ambiance (0 to 10);
  - the sun: Azimuth (0 to 359.99°), Elevation (−90 to 90°), Scale (0.25 to 20), Glow focus (−2 to 2), Glow size (0 to 1.99), Star brightness (0 to 500) and Show beacon;
  - the moon: Azimuth, Elevation and Show beacon;
  - the clouds: Cloud coverage (0 to 1) and Cloud scale (0.01 to 3).
- **The sun's and the moon's rows carry their name** ("Sun azimuth", "Moon elevation"), since the rail has no headings inside a section.
- **Two of the window's sliders go to Haze:** Haze horizon and Haze density (0 to 5 each) join the rail's Haze section, under Haze start and Haze opacity, so haze has one place.
- **The two trackballs are not drawn.** Azimuth and Elevation set the same two values, and the result shows in the picture.
- **Cloud image and Water image stay in the classic window.** They need the texture picker, which is a classic window and cannot draw in camera mode.
- **Rows:** a value with a range is a slider with its value after it, and a colour is a swatch. A changed row has the dot of a changed setting, and with the pointer on the row the dot is the reset arrow, as in Settings (decision 8; rule 7.12).
- **Reset,** in the section's heading, drops the personal lighting and returns to the shared environment. It is the window's Reset.
- **How the two sections divide the work.** Sky and time says which sky and when: the time of day, Sunrise, Noon, Sunset and Midnight, Freeze the sky, Pause clouds, and the sky effects (aurora, star count, meteors). Lighting says how that sky lights the picture: its colours, the sun and the moon placed by hand, brightness, and how much cloud. No value is set in both.

**Why.** The rail is Photo Studio in camera mode (decision 9.3), and it is the one surface that is worked with the picture in view. What people leave camera mode for is added to the rail, and lighting by hand was asked for first. A section of its own keeps Sky and time short and keeps two jobs apart: choosing a time of day is one click, and tuning light is many small moves.

**Cost.**

- About twenty rows in a rail 300 dp wide. The section scrolls, and while it is open the sections below it are out of view.
- The same values have two front ends, the classic window and the rail, and must come from one model (rule 11.7).
- The kit needs a colour popover. The classic colour picker cannot draw in camera mode.
- Without the trackballs the sun is placed with two sliders, which is slower than dragging a ball.
- Cloud image and Water image cannot be reached in camera mode.
- Reset in Lighting and "Use shared environment" in Sky and time do the same thing, because the time presets and the lighting change one personal environment. One of the two may go.

**Before.** Until 2026-11-23 the rail had no Lighting section, and lighting by hand meant leaving camera mode for the classic window.

---

## 10. Workbenches: dense tools such as the Edit window (draft)

**Question.** How does a dense expert tool fit rules written for play, without losing what builders rely on?

**Proposal** (board 12). A workbench is a tool opened on purpose to do a job. It is exempt from the at-rest rule (rule 2.1) and the budgets (rule 1.4): every field a builder uses daily stays on screen. Every other rule holds.

- This viewer's Texture tab order and names, grouped: Surface, Material, Placement, Media.
- **Every face carries PBR and its Blinn-Phong fallback, and both are always reachable.** The Material group says what the selection has on each side; the PBR / Blinn-Phong / Media switch picks the side being edited, and the world shows that side. Previewing Blinn-Phong shows twice: a pill in the header and one over the world, with Back to PBR (rule 6.4). The PBR material stays applied.
- Maps stacked, not tabbed. Placement is one table, a row per map. Mixed values say "mixed". Numbers step with the wheel and scrub by dragging. A dot marks a changed value; Reset changed puts them back. A group can be kept open with its pin. The classic Edit window is the last row of the window's ⋯ menu and stays the default until a builder switches.

**Decided: a section in the principles, once a second workbench is drawn.** Workbenches become a short "Workbenches" section of the principles that names the tools that qualify (Edit, the land tools, the texture picker, the material editor). It is written when a second workbench is drawn. Until then this decision stays a draft, and a PR for board 12 states its exception to rules 2.1 and 1.4, as the principles ask of any design that fails a test. Considered: keeping it a decision made tool by tool.

**Why.** Builders rely on density, on the PBR / Blinn-Phong split and on habits from the classic window. Hiding fields to meet 2.1 and 1.4 would cost them all three. A section in the principles makes the exemption one rule rather than a fresh argument per tool, and waiting for a second workbench means the section is written from two drawn cases, not one.

**Cost.**

- Until the section exists, every workbench PR carries a written exception to rules 2.1 and 1.4.
- A workbench covers more of the world than any surface of play.
- The classic Edit window stays the default until a builder switches, so two Edit windows are kept up.

---

## 11. Visual language

**Question.** What do surfaces, type and colour look like so that text reads over any world and every surface speaks the same way?

**Chosen** (rules 5.1 to 5.6, 6.5, 10.1 to 10.6; all boards).

- **Kit values:** semibold 600 for strong text, never bold 700; radius 6 for rows and controls, 14 for popovers and menus, 16 for panels and cards; a 28 dp top bar, 22 dp controls, 28 dp tabs. A switch is a 30 by 16 dp track with a 12 dp knob: on, the track is the accent; off, it is a muted grey (`#5c6474` dark, `#9aa1ab` light); the knob is light in both states, the text colour in the dark theme and white in the light (the design owner, 2026-11-29; until then the on knob was the dark on-accent colour and the off track a faint chip with a grey knob). Everything is in dp and follows the UI scale. Considered: the first build's 700 / 10 / 32 / 26. Camera mode was tightened to the chosen values.
- **Nested corners are concentric** (the design owner's decision, 2026-11-22; rule 5.4; every board). A rounded shape inside another takes the outer radius minus the inset between them, never less than square: the buttons and chips in the top bar's pills and the pins on a fitted pin bar 11, rows in a menu 8, segments in a segmented control 4, and controls 10 dp inside a panel or card 6, which is why panels and cards are 16 where they were 10. In Fit to content the command field is the top bar's centre pill itself, not a field in a pill. Why: curves that follow each other read as made with care, and mismatched ones look slightly wrong without people knowing why; the owner saw it in the top bar, where the field's 6 dp corners sat inside a 14 dp pill. Considered: keeping the role radii only (6, 10, 14), which put a 6 dp field 3 dp inside a 14 dp pill; and squaring every inner shape whose inset reaches the radius, which made card buttons and fields square. Cost: panels and cards are rounder than before, a radius per nesting to compute and keep, and the build's kit has to follow. Board 11 is drawn from the built camera mode and keeps its radii until the build changes.
- **List rows:** 28 dp, and a dense row of 22 dp for long lists (People, Contacts, Inventory), chosen by the list, not by the user (rule 5.2). People moves from its built 24 dp to 22; Inventory is built at 22. Considered: 28 dp everywhere; a dense row at 24 dp; a density setting.
- **Profile pictures are round** everywhere: chat, cards, lists (rule 5.4). Considered: round in the chat column and square with a 6 dp radius on cards and in lists (an earlier draft).
- **Surfaces are mostly opaque with a blur:** `#10151e` at 92% for the top bar, pin bars, docked panels and stream lines, `#19202d` at 94% for raised surfaces (the logo's ink since decision 18; `#10141a` and `#181d26` before), and a 12 dp blur of the world behind them. Considered after the first in-game test: fully solid with no blur. The blur stayed once the bright rim (next point) was fixed.
- **Borders never show the world.** A border is the line colour laid over its surface colour, a solid tint. The first in-game test taught why: a see-through border over a bright (HDR) world image shows as a bright, world-coloured rim round a panel.
- **No text outline.** Camera mode showed that a 1 px outline roughens small text; opaque-enough surfaces make it unnecessary.
- **No box shadows.** Depth comes from the scrim and the raised surface.
- **One icon set:** the line icons drawn on the boards, everywhere (top bar, status area, pins, menus, cards). The first build mixed classic bitmaps in.
- **Colour is one vocabulary** (rule 6.5). The same colour means the same thing on every surface: a person's or group's name semibold in the text colour; a friend's name, where people are listed, blue and semibold (with the friend icon after it while Mark friends with an icon is on); an object amber, with its icon; an emote green and italic; a system line grey; your own lines plain; status values good / warn / bad; links accent and underlined. The colours of objects, system lines and chat text follow the viewer's chat colour settings (decision 6.7), so people's own colours carry over. Every colour also has a second cue, so nothing depends on colour alone; the one exception is a friend's blue while the friend icon is off, where the hover card says Friend (decision 7).
- **Friends' names are blue; the friend icon follows them while Mark friends with an icon is on** (rule 6.5; the design owner's decision, 2026-11-22, decision 18, 2026-11-28, and the design owner's decision of 2026-11-29: until then the icon always followed the name). The blue is the logo's, #99baea in the dark theme and #2b4877 in the light, the colour of a friend's name tag in the world; the accent is the logo's purple. Before: pink, as follows. Pink (#f28bd2 in the dark theme, #a3247c in the light) is the one hue left that is far from accent blue and not taken by green, amber, grey or good / warn / bad; it keeps 7.6:1 contrast on dark raised surfaces and 6.3:1 on light ones. Not in the chat log or the stream. Considered: violet, too close to accent blue at the size of a name; teal, between accent blue and emote green.
- **Everyone else's name is neutral** (the design owner's follow-up, 2026-11-22; rules 5.5, 6.5): semibold in the text colour, so a friend's blue is the one coloured name in a list. Why: pink beside accent blue read as two colours of the same weight, and it took a second look to tell them apart. Cost: in chat a name and the words after it differ only by weight and the colon, and accent no longer marks a name as something to click (its weight and the pointer do). Before: until this follow-up, other people's and groups' names were accent blue, and friends were pink in the chat log and the stream too.
- **Accent text is a link, nothing else** (rule 5.5). An inline action (Reset changed, Back to PBR, "Search all residents…") is a link and is underlined. In search results the kind is muted and the matched letters are semibold. A state that is on is a pill in tint and semibold. Considered: widening rules 5.5 and 6.5 so that accent also means an inline action, a search match and a state that is on.
- Emotes are italic, which ships the font's italic face (same licence).
- Dark and light themes from the same tokens (board 13).

**Why.** Text must read over any world (rule 10.2): opaque-enough surfaces do that without an outline, and solid borders keep world colour out of the edges. One vocabulary for colour and one icon set mean a thing learnt on one surface is known on all of them. No reason is recorded for the kit values (600, 6 and 14, 28 / 22) beyond their being the values the boards were drawn with; 16 for panels and cards follows from the concentric corners. The dense row answers testers who asked for lists as compact as possible; 22 dp is already one of the heights of rule 5.2 and is what Inventory is built with, where 24 dp would be a seventh height, and a density setting fails rule 1.6. Round pictures match the build and every board, so a person looks the same in chat, on cards and in lists: the picture's form of "the same drawing everywhere" (rule 10.6). Accent stays with links because a colour means one thing (rule 6.5); if it also meant actions, matches and states, a link in a search result could not be told from a match.

**Cost.**

- Two more font files.
- Camera mode is shared with the classic interface, so its type change shows there too.
- Chat colours read from settings are a second source of colour beside the theme, and a person's custom colours may clash with the light theme.
- One more colour in the vocabulary. Pink and the bad red of status values are both warm, though one is only ever a name and the other only ever a number. The classic chat colour settings have no friend colour, so friends' names cannot be recoloured, like names and emotes.
- Lists have two row heights to choose between, and People's rows shrink from 24 to 22 dp.
- A round crop cuts the corners off a square profile picture.
- Inline actions carry an underline, which is busier than plain accent text, and a match in semibold stands out less than one in accent.

---

## 12. Replacing classic windows

**Question.** When does a new panel take over from a classic window?

**Considered.**

- **A. Only at full parity, behind a development switch** (the first build).
- **B. Per-window fallback switches.**
- **C. Rule 11.4 as written:** a rebuilt window is used once it does its main job at least as well; anything not rebuilt opens its classic window.

**Chosen: C.** In the new interface the new Chat, People and Inventory panels are always used. One routing table sends every way of opening the matching classic windows to them: pins, the command surface, the Menu, incoming messages and the classic menu items and keys. Every other window opens as its classic window. The new panels honour RLVa as the classic ones do. Panels are built in the kit end to end (rule 11.7), never classic windows dressed up. The classic interface gets no further work to keep it level with the new one.

**Why.** A parity gate means nothing new is ever seen; per-window switches mean two interfaces to support for good.

**Cost.**

- The new panels must carry everything the classic ones are trusted with, RLVa first.
- A few classic paths still open the classic conversations window directly until they are routed.

### 12.1 Open classic on every new window

**Question.** Each new window keeps a way to its classic window, as the last row of its "where it lives" menu ("Open classic Inventory", "Open the classic People window"; rule 1.3, decision 3.1). As more windows are converted (Settings, Edit, the item windows), should each keep that row, or should the interface be all new or all classic?

**Considered.**

- **A. All or nothing:** no classic link on any new window; the interface switch is the one way back to classic.
- **B. Keep Open classic on every new window,** as the windows built so far and rule 1.3 already have it.

**Chosen: B** (the design owner, 2026-11-29; rule 1.3; idea 2). Every new window keeps "Open classic …" as the last row of its menu, under a line, and nothing on its face links to classic. The new window still does everything its classic window does: the row is a way out, not a stand-in for a missing feature (rule 11.4). **The login screen is the exception:** it has no link to the classic login screen (decision 23).

**Why.** The design owner first preferred all or nothing, then chose consistency: the windows already built and the principles have the row, and one window without it would be the odd one out. One row in a menu costs the face nothing.

**Cost.**

- Two versions of each converted window stay reachable, and someone may stay on the classic one.
- The row has to be kept on every new window, and checked in review.

---

## 13. Settled questions

Smaller points, each settled. The reason follows where one is recorded.

- **Panels are built in the kit end to end** (frame and content), not classic windows recoloured or kit content in a classic frame. Why: mixing the two couples focus, input and window rules across interfaces that should never break each other (rule 11.7). Cost: one layout system has to be written for the new interface.
- **Menu labels** are kept as they are; the menu files are not touched. Why: changing them would change the classic interface too. Cost: the Menu shows classic wording and title case (decision 1).
- **Right-drag orbit** is on by default in the new interface, unchanged in classic. Why: play and camera mode then match. Cost: none recorded.
- **Group chat Off** is possible: per-group options already exist, and On / Quiet / Off map onto them. New groups start Quiet. No reason or cost is recorded for the Quiet default.
- **Keys:** `F10` the Menu, `Tab` in play (newest chat to you), `Alt+L` the place field (decision 1.1), and in camera mode `H`, `R`, `F1` and `T` (the chat line, decision 9.2). Why `F1` and `R`: `?` needs `Shift` on some keyboard layouts, and `P` read as Program. No cost is recorded.
- **The world view for stretched panels and Full width bars:** extend #918 (size the 3D view to the visible area) from the top bar to all four edges. Until then they lie over the world, capped at a third of the window. Why: the avatar stays centred in what is left (rule 2.4), and less is rendered. Cost: renderer work (see the engineering notes below).
- **"Use the classic interface"** in the Menu sets the interface switch to classic and asks for a restart. There is one switch, no per-surface toggles. Why: per-surface toggles mean two interfaces to support for good (decision 12). Cost: a restart.
- **"Second Life: X is online"** is written in sentence case ("is online") in the stream. Why: the line is drawn by the new interface's stream, and rule 4.5 exempts only classic labels shown in the generated Menu and in search. Cost: the same event reads "is Online" in the classic interface. Considered: keeping the classic string as it is.
- **L$ is written against the number, with no space:** L$10, L$1,250 (rule 4.6). Why: it is how prices are written throughout the classic interface and its menus, the upload fees included, and a symbol set against its number cannot be split across two lines. Cost: the classic status bar writes the balance with a space, so the same balance reads "L$ 1,250" there and "L$1,250" in the new status area. Considered: a space everywhere, which would change the classic menu labels the upload list shows.
- **One note for a saved snapshot: "Snapshot saved to disk", with Show in folder,** in play and in camera mode. Why: a note names the thing it reports (rule 4.9), and in play nothing else on screen says what was saved; "to disk" is the destination's own name in camera mode (rule 4.4), where "Pictures" named a folder the person may have changed. Cost: one string to change in the built camera mode (engineering notes). Changed for camera mode on 2026-11-23: its note keeps the words, adds a second line with the picture's size and drops Show in folder (decision 9.1).
- **Board 11 follows rule 4.5: "Grid: thirds".** Why: the chip is drawn by the new kit, so the exemption for classic labels does not cover it, and the board already keeps the kit's rules where the build differs. Cost: one more string for the build to change (engineering notes). Considered: leaving the board as built.
- **The upload list's labels are the design owner's:** Image, Sound, Animation, Model, Material, Bulk upload (Bulk upload last), with the fee in the label where the classic menu has one (decision 1; board 13). The build's generated list is to follow them.

---

## Decisions of 2026-11-28 (14 to 19)

Six questions raised by the maintainer's review of the build and by what still opens a classic surface in the new interface. Each is drawn on a board of the same number; board 17b keeps the option decision 17 did not choose. The design owner decided five of them on 2026-11-28 (14, 16, 17, 18, 19) and the sixth, 15, on 2026-11-29, and the rules and decisions above were changed to match where they said otherwise.

---

## 14. The world menu

**Question.** A right-click on an avatar, an object, yourself or the ground still opens the classic context menu (or the classic pie, for someone who switched pies on). What does the new interface show instead?

What classic has, read from `menu_avatar_other.xml`, `menu_object.xml`, `menu_avatar_self.xml`, `menu_attachment_self.xml`, `menu_attachment_other.xml`, `menu_land.xml` and their `menu_pie_*` twins: about 30 rows for another avatar in four submenus (Appearance, Actions, Manage, and the rest at the top level), about 45 for an object, 25 for yourself, 7 for land. Rows that cannot apply are mostly greyed rather than hidden; debug rows hide behind settings; harmful rows (Block, Freeze, Eject, the estate tools, Delete, Return) sit anywhere in the list. The pie has the same callbacks in a different order, with a few rows of its own (Go here, Give card, Script info, Gestures). `UsePieMenu` is off by default.

**Considered.**

- **A. Keep the classic menus in the world** (today). Nothing to build; the one classic surface left in play, in another font, with greyed rows that never apply.
- **B. Show the classic menus in the kit's style** (`SSNewUIMenus::showClassicPopup` already does this for chat). Cheap, and keeps every row; keeps the classic order and wording, the greyed rows that never apply, and harm in the middle of the list.
- **C. A kit menu per kind of thing clicked, hand-made, from the classic rows.** The same callbacks, grouped and trimmed by the rules.
- **D. A kit pie.** Fast for people who learnt the pie; eight slices hold less than a nine-row menu, and a pie is a second surface type (rule 11.2).

**Chosen: C** (the design owner, 2026-11-28; board 14; rules 1.4, 2.10, 4.1, 6.2, 6.5, 7.8, 7.9, 8.4).

- **One menu per kind:** another person, an object, yourself, land. Something you wear adds its own group (Edit item, Touch, Detach, Drop, Show in Inventory, Object profile) above "You ›", which holds your own menu; someone else's attachment is their person menu with an "Attachment ›" group (Object profile, Inspect, Hide this attachment, Copy its UUID).
- **The first line names what was clicked,** as a label, not a row: small muted text with the name semibold and muted too ("Lantern Vendor · Hollis Marsh's"), no hover, ruled off from the rows by a 1&nbsp;dp line in the border colour. It is centred between the menu's top edge and that line: 6&nbsp;dp above its 14&nbsp;dp line of text (the menu's own padding; the label adds none) and 6&nbsp;dp below it to the line, then 4&nbsp;dp from the line to the first row. (Until 2026-11-29 the label added 6&nbsp;dp of its own above, 12 in all against 4 below, and the name sat low against the line; the design owner.) A right-click in a crowd can land on the thing behind, and the name is the check. (Drawn first in the text colour at row size, it read as a row or a button; the design owner, 2026-11-28.)
- **At most nine rows at the top** (rule 1.4), in order of likelihood, then More. For a person it is the person menu of board 8 (rule 7.9: the same menu from the name and from the avatar), with Zoom in added; the world's own rows go under More after the person menu's: Teleport to, Appearance › (draw normally, always in full, never in full, hide until I log out, hide always, cel shade, refresh textures, reset skeleton, reset skeleton and animations, refresh animations, render exceptions), Copy › (name, display name, user name, profile link, UUID), and for a parcel or estate manager Freeze, Eject from this parcel and Estate › (send home, kick, ban).
- **Absent, greyed, red.** A row that cannot apply here is absent (rule 2.10): Add friend for a friend, Edit and Take on an object you may not change, Return for someone who does not manage the land, Buy this land where it is not for sale, Touch on an object with no touch script, the debug rows unless their setting is on. A row that could apply but not now is greyed and says why on pointing (rule 6.2): Call while voice is off, Fly where the parcel forbids it, Build here where only the owner's group may build. Harm is the last group (rule 8.4), and what destroys is red (rule 6.5): Block, Mute this object, Eject, Return to its owner, Delete. Report is not red.
- **Words.** Classic words stay where they pass rule 4.1 (Touch, Sit here, Object profile, Inspect, Zoom in, Pay). Where they do not, the row says what you get (rule 4.3): Derender becomes Hide this object / Hide this avatar, Sounds becomes Show its sounds, Return becomes Return to its owner, Go Here stays Go here and comes back from the pie into the menu. Sentence case (rule 4.5): this menu is hand-made, not generated.
- **Pie menus.** Someone who has switched pies on keeps the classic pie in the new interface for now (the design owner, 2026-11-28). A kit pie (D) stays a later option, with the same rows and the same rules.

**Why.** The world menu is opened dozens of times an evening and is the last classic surface of play. Classic's menus show everything the code can do; this one shows what the person can do with this thing here, which is shorter and says why when the answer is "not now". The greyed reason for Build here answers one of the questions most asked by new residents. Making the avatar's menu the person menu means a person has one menu, wherever their name or their body is clicked.

**Cost.**

- Four hand-made menus to build and keep, against about 110 classic rows; each new classic row has to be placed by hand, or it is missing here until it is.
- Rows move: people who know the classic Manage › and Actions › submenus look for Block and Copy UUID in new places.
- The person menu's More grows past nine rows with the world's rows added; rule 1.4's nine is kept for the top level only.
- Hiding rows that cannot apply means a row's absence must be learnt (Return shows only on land you manage).
- Until a kit pie exists, pie users see the classic pie in the new interface: one classic surface left, by their own choice.

**Before.** A right-click in the world opened the classic context menu, or the classic pie, in both interfaces.

---

## 15. The status area's popovers

**Question.** Pointing at the status area's volume, media, graphics presets, camera presets and gestures icons opens the classic status bar's pull-downs (`panel_volume_pulldown.xml`, `panel_nearby_media.xml`, `panel_presets_pulldown.xml`, `panel_presets_camera_pulldown.xml`, `panel_gesture_sets_pulldown.xml`, via `LLStatusBar::showPulldown`). Rule 11.7 says the new interface is new-kit end to end. What do they become? (Notifications and the L$ chip already open kit surfaces; the parcel, network and bandwidth parts open full classic windows, which are decision 12's business. There is no voice part in the status area: voice is the Speak pin.)

**Considered.**

- **A. Keep the classic pull-downs** (today).
- **B. Kit popovers with the classic contents as they are**, the Debug column and all.
- **C. Kit popovers, trimmed to what is changed during play,** with settings left to their home in Settings.
- **D. One combined "quick" popover** for all five. One door to learn, and a long popover that has to be read every time.
- **E. C, with the switches kept in the volume popover** (board 15, option B): the four classic switches, Streaming music, Streaming media, Voice chat and Gesture sounds, as switch rows under the volumes and above the link to Sound and media settings, the same components as in Settings (rule 1.5).

**Chosen: C** (the design owner, 2026-11-29; board 15, option A, live under the volume icon; rules 1.5, 2.2, 2.5, 4.1, 7.8, 10.6, 11.7; decision 8.2). E was drawn beside it, as option B in the inset, and not chosen.

- **The surface** is a popover: a menu's raised surface, radius 14, 6 dp inside, under its icon and right-aligned to the status area.
- **How it opens.** After the 0.3 s rest the build already uses, by a right-click on the icon (rule 7.8) and from the keyboard on the focused icon. A click keeps its job: volume mutes everything, media plays or pauses all, and the other three open their popover. A popover opened by pointing takes no focus and stays while a slider in it is held (rule 2.5).
- **Volume:** seven rows, All first and then by how often each is changed: Voice, Music, Media, Sounds, Ambient, Interface (the classic "Buttons", renamed for rule 4.1). A row is its mute button, its name, a 108 dp slider and its value in per cent; muted, the row shows the crossed speaker and "Off". The switches for streaming music, streaming media, voice chat and gesture sounds are settings, so they stay in Settings, Sound and media, and the popover's last row is the link "Sound and media settings" (rule 1.5).
- **Media:** a segmented choice in place of the classic Show list (All, This parcel, Elsewhere, On avatars), then what plays, playing first, each with its play or pause button, its name and its kind and distance. The chosen row opens its volume and Zoom in under it. Play all and Stop all end the popover, with the link "Media settings". The classic Proximity, Visible, Class and Debug columns go; kind and distance are in the row.
- **Graphics presets and camera presets:** as decision 8.2 has them.
- **Gestures:** the gesture sets, the active one ticked, and Manage gesture sets.

**Why.** These are the last classic surfaces that appear in play without the person asking for a classic window. What people do in them during play is turn something down, switch something off, or pick a preset; the rest is setup, and setup has its home.

**Cost.**

- Five popovers to build, with sliders and live media rows.
- The streaming and voice switches are one link further away than in the classic pull-down.
- The volume rows change order, and "Buttons" becomes "Interface".
- The media popover drops the classic debug columns; someone debugging media opens the classic window from the Menu.
- A right-click on a status icon gains a meaning; nothing used it before.

**Before.** The status area's icons opened the classic status bar's pull-downs. Option B (E), drawn on board 15 for the owner to compare, kept the four classic switches in the volume popover; it was not chosen, because the popover would hold two controls that both silence a source, and the switches are settings with a home of their own.

---

## 16. The default interface size

**Question.** One setting, the classic UI scale (`UIScaleFactor`, default 100%, range 75% to 400%), sizes both interfaces, multiplied by the scale the operating system reports. On a 4K screen the system leaves at 100%, the interface is drawn for a screen twice the height of the one in front of the person: text is about 2 mm tall on a 27-inch screen. The maintainer: "at 4K the default size is quite small". How should the default be chosen?

**Considered.**

- **A. Leave it** (today): the system's scale times 100%.
- **B. From the screen's height in pixels, when the system is at 100%:** the largest of 100%, 125%, 150%, 175% and 200% that leaves at least 1440 dp of height.
- **C. From the monitor's physical size** (its reported size in millimetres): the truest answer where the size is known.
- **D. Ask once,** at the first login, with a preview.

**Chosen: B, as a value named Automatic** (the design owner, 2026-11-28; board 16; rules 1.6, 8.8, 11.5).

- **Automatic** is the setting's new default value. When the system already scales the screen (a laptop at 200%, a 4K screen set to 150%), Automatic is 100%, so the person's own system choice stands. When the system is at 100%, Automatic is the largest step that leaves at least 1440 dp of height: 1920 × 1080, 2560 × 1440 and 3440 × 1440 stay at 100%, 3840 × 2160 gets 150%, 5120 × 2880 gets 200%.
- **It is worked out again when the window moves to another screen,** and shows what it picked: "Automatic (150%)".
- **Choosing a size by hand ends it.** The row is "Interface size" in Settings, Interface, a long choice of Automatic and 100% to 200% in steps of 25%; the classic slider, with its full range, stays under Advanced for exact values.
- **Nobody who chose a size loses it:** a saved `UIScaleFactor` that is not the default is kept as a size chosen by hand.

**Why.** 1440 because a 27-inch 4K screen at 150% shows the same number of dp as a 27-inch 1440p screen at 100%, the size most people already read at that distance. B needs only the screen's size in pixels, which every system reports correctly. C was not taken because many screens, televisions most of all, report no physical size or a wrong one, and a rule that is right only sometimes is worse than a simple one. D asks a question before the person has seen anything worth sizing.

**Cost.**

- A default changes for everyone on a large screen at 100%, classic interface included, since both share the setting (rule 11.5: everyone with a 4K or 5K screen at 100% sees a larger interface after the update, once).
- A 1440p screen stays at 100%, which some find small on a 32-inch screen; they choose a size once.
- "Automatic" is a value that changes by itself when the window changes screens, which a person who wants the same size everywhere has to turn off by choosing one.
- Classic windows saved at a size and place for 100% open larger at 150%, and some may run off the screen until moved once.

**Before.** The default was 100%, multiplied by the system's scale, whatever the screen.

---

## 17. Pin bars that grow into a grid

**Question.** A side pin bar is one column of 44 dp pins centred on its edge, and past the room it has the last place becomes More (as built). The maintainer: the left side "should be a grid with this many buttons so you don't have to move the mouse as far"; with the default buttons a column is fine, but it scales badly when people add more. He also floated "a single central bar for the left side and the search".

**Considered.**

- **A. A column with More** (today).
- **B. A column that becomes a grid:** one column while the pins fit in half the edge, then a second and a third, then More.
- **C. Always a grid,** two columns from the first pin. Short, but wider than it needs to be for the few pins most people have.
- **D. One central bar** (the maintainer's alternative, board 17b): four pins either side of the command field, the rest in a grid that opens from More under the field.

**Chosen: B** (the design owner, 2026-11-28; board 17; rules 1.8, 2.3, 5.2, 8.8). D was not chosen; board 17b keeps it for the record.

- **One column while the pins fit in half the edge's height,** worked out from the window: eight pins on a 720 dp window, twelve on a 1080 dp one (as many 44 dp pins as half the window's height holds, no more than the room between the top bar and the bottom). The next pin starts a second column beside the first, and then a third. Past three columns the last place is More, as built.
- **Pins fill a column before the next one starts,** nearest the edge first, so adding a pin never moves the pins already there (idea 3), and the Add slot takes the next free place.
- **The surface is the rectangle round the columns,** in Fit to content like every bar, centred on the edge, with the grip on its inner edge and the same edge tab when folded.
- **With the bar's names switched on** a pin is too wide for a grid: the bar stays one column and overflows to More.
- **The bottom pin bar was not affected** by this first decision: a row is already a short reach. The follow-up below changes it.

**Why.** The reach to a pin is what grows with a long column; a grid keeps every pin within a quarter of the screen's height of the middle of the edge. Half the edge is where the column starts to cost more reach than a second column costs width. B keeps rule 1.8 and the bar's every other behaviour, and asks nothing of people who have five pins. D puts everything in one place, but its grid is two clicks away, its eight icons alone are not on rule 4.7's list, it takes the top bar past its budget (rule 1.4), and on a narrow window the field and the pins compete for the middle.

**Cost.**

- A grid of icons is harder to scan than a column of the same icons; the names are only on pointing.
- A three-column bar is 134 dp wide (three 44 dp columns and its border), three times a column's world.
- A second and third column look unbalanced while they are short (two pins beside eight).
- Rule 1.8 grows a sentence for the grid.

**The bottom pin bar** (the design owner, 2026-11-29; board 17, crops 4 to 6; rules 1.8, 4.7). The maintainer's complaint was really about the bottom bar: he has many pins there, and names do not scale. With the default four pins nothing changes.

- **Icon and name while they fit:** while the row of pins with their names, and the Add slot's "+ Add", fits in half the window's width (640 dp on a 1280 dp window), the bar is as today. The starter set (Speak, Inventory, Appearance, Snapshot) is about 400 dp.
- **Past half the width the names go,** on their own: the bar shows icons only, each pin 34 dp wide and 2 dp from the next (36 dp a place), so 17 pins make a row on a 1280 dp window. The names come back when they fit again (a wider window, fewer pins). Pointing at an icon gives its name. The bar's names switch now means "show names while they fit".
- **Then rows:** when the icons fill the row, a second row starts above the first, then a third; past three rows (51 places on a 1280 dp window) the last place is More, as built, and the Add slot keeps its place. The bar is 28 dp tall with one row, 52 with two and 76 with three (24 dp a row), and grows upward from its edge.
- **Rows fill like the side grid:** the bottom row fills left to right before the row above starts, so adding a pin never moves the pins already there; once a second row starts the bar keeps a full row's width. The Add slot takes the next free place.
- **Every style:** Fit to content is the rectangle round the rows, centred on the edge. Full width is the strip, as tall as the rows, the rows centred in it, and it still meets a Full width side bar in one L. No background keeps each pin its own pill, 4 dp apart both ways.
- **Kept clear:** while the bar is out for good (kept open, or Auto-hide bars off), classic windows stay above it, the way they stay below the top bar, so a taller bar never covers a window's lower edge.

**Cost.** Icons alone on the bottom bar join rule 4.7's list: the names are on pointing only once there are many pins. A bar that drops its names when a pin is added changes look in one step; the pins keep their order and the bottom-left pin its place.

**Before.** A side pin bar was always one column, with More in its last place when the column was full. The bottom pin bar was one row, icon and name unless its names were switched off, with More in its last place.

---

## 18. Slipstream's colours

**Question.** The kit's accent is a generic blue (#6aafff) and a friend's name is pink (#f28bd2, decision 11). The maintainer: friends showing pink "should use Slipstream's colors", and "the UI ought to make use of Slipstream's colors by default". What are Slipstream's colours, and which tokens take them?

**The brand,** from the repo: the logo is a blue (#99BAEA) and a purple (#A579D6) on an ink tile (#10151E), with a white stroke (#EDF2F7) (`icons/slipstream/README.txt`, the SVGs and PNGs of the logo, `skins/slipstream/colors.xml` SlipstreamBlue and SlipstreamPurple). The skin adds a deep blue (#2B4877), a deep purple (#6E48A8) and the Log In button's gradient between them (#345592 to #6E48A8). In the classic Slipstream skin, purple is the emphasis colour (EmphasisColor, default buttons, mentions, the pie's selection) and a friend's name tag over their head is the logo blue (NameTagFriend).

**Considered.**

- **A. Keep the kit's blue and pink** (today).
- **B. The logo's blue as the accent, its purple for friends.** The accent stays a blue, close to today's. A friend is purple in every list and blue over their head, and the stream's lines addressed to you are already violet.
- **C. The logo's purple as the accent, its blue for friends** (the classic skin's own split).
- **D. The gradient** for filled buttons and the selection. It is the Log In button's look, and a gradient is decoration (rule 5.5).

**Chosen: C** (the design owner, 2026-11-28; board 18 and every board since; rules 5.5, 6.1, 6.5, 10.1, 10.2, 10.4).

| Token | Dark | Light | Before (dark / light) |
| --- | --- | --- | --- |
| accent | #A579D6, the logo's purple | #6E48A8, the skin's deep purple | #6aafff / #1858b8 |
| onAccent | #10151E, the logo's ink | #ffffff | #0b1220 / #ffffff |
| selected | accent at 18% | accent at 12% | blue at 17% / 12% |
| friend | #99BAEA, the logo's blue | #2B4877, the skin's deep blue | #f28bd2 / #a3247c |
| surface, bar | #10151E at 92%, the logo's ink | unchanged | #10141a at 92% |
| raised | #19202D at 94% | unchanged | #181d26 at 94% |
| border, strong border | #2A3242, #3B4558 | unchanged | #2a2f38, #3b414b |
| best (new) | #6AAFFF | #1858B8 | none: the frame rate's top band was the accent |

- **Each still means one thing.** The accent keeps its four jobs and no others (rule 5.5): the one filled button, the tint of a selection, the on part of a control, links (underlined). The friend colour is still only a friend's name where people are listed, with the friend icon while Mark friends with an icon is on (rule 6.5; decision 7). Objects stay amber, emotes green, system lines grey, status values good, warn and bad.
- **The frame rate keeps its blue** (the maintainer's call, 2026-11-28): its top band, from 60 fps, is blue, so it gets a token of its own, `best`, the blue the accent was before, and does not follow the accent to purple (decision 1).
- **Contrast** (rule 10.2): purple text on the raised surface 4.9:1, the blue 8.2:1; ink on a purple button 5.5:1; on light, 6.7:1 and 9.2:1.
- **The stream's lines addressed to you** keep their own violet tokens (`imLine`, `imEdge`, `imTag`, `imText`) and their lock tag. Their violet is now near the accent's purple; they are told apart by the line's own surface and the tag, and the build review should look at the two side by side.

**Why.** C is what the classic Slipstream skin already does, so a friend has one colour everywhere: the name tag over their head and their row in People are the same blue. Purple as the emphasis is what Slipstream's own buttons and mentions already wear. B would make a friend two colours, purple in lists and blue in the world, unless the classic name tag colour changed too, which changes classic. The neutrals move to the logo's ink because the kit's grey-blue was already within a few steps of it.

**Cost.**

- Rule 6.5 and decision 11 change their friend colour from pink to blue, and the accent from blue to purple; every board was redrawn.
- Purple is lower in contrast than the old blue (4.9:1 against 8:1), still above AA, so links and the accent's text are a little less bright.
- A friend's blue and the accent's purple are both cool and both light; they are told apart by hue and by the friend icon and the link's underline, not by warmth, as pink and blue were.
- The violet of the lines addressed to you sits near the new accent.
- Anyone who liked the blue accent now has no way back but a theme; there is no accent setting (rule 1.6).
- One more token, `best`, used only by the frame rate.

**Before.** The accent was a generic blue (#6aafff dark, #1858b8 light), a friend's name was pink (#f28bd2, #a3247c; decision 11), and the surfaces were #10141a and #181d26. The frame rate's top band used the accent.

---

## 19. Nearby's readouts

**Question.** The classic Nearby list in People is a table with columns: the picture, the name, voice level, in your region / on your parcel, typing, sitting, payment info (off by default), notes, account age, seen, and range (the classic radar panel that the People window's Nearby tab embeds). It colours the range by chat and shout distance but does not group. The new Nearby list (board 9) groups people into "Within chat range" and "Further away", friends first, and shows the picture, the name, the friend icon and the distance. The model already holds the rest (typing, speaking, voice, region, parcel, sitting, payment, notes, age, seen) and puts it only in the row's tooltip. The maintainer: people will want what the radar gives, without columns, and he likes the chat-range grouping.

**Considered.**

- **A. Columns** (classic). Everything at a glance in a wide window; fails rule 5.3's one-line, column-free list at the panel's width, and most columns are empty most of the time.
- **B. A second line per row** with the readouts as a caption. Two-line rows fail rule 5.3 and halve the list.
- **C. Groups for place, marks for what changes, the tooltip for the rest.**
- **D. Filters** (chips for parcel, region, typing). Hide people instead of telling about them.

**Chosen: C** (the design owner, 2026-11-28; board 19; rules 3.1, 3.2, 3.6, 4.7, 5.2, 5.3, 6.1, 6.3; decision 7).

- **Groups by place, in this order:** Within chat range (the region's chat range, 20 m on most regions), On this parcel, In this region, In nearby regions. Each person is in the first group that fits. Within a group, everyone by distance, friends included (decision 7; until 2026-11-30 friends came first). Each group header shows its count (rule 3.2). An empty group is absent.
- **Marks after the name,** each an icon from the set, muted, saying its word on pointing (rules 4.7, 6.1): Speaking (the speaker, in the text colour while live, the speaking mark of board 7a), Typing (the speech bubble), Your notes (the page). At most two show; the live ones win.
- **A new account shows its age in words,** "2 days", in a small chip, while the account is younger than a week (the classic age alert's threshold, `RadarAvatarAgeAlertValue`, 7). It is the one mark with a number, because a new account is what that alert is for.
- **The tooltip carries the rest,** laid out as rule 3.6 asks: the name, the group and distance, sitting, when they arrived, the account's age, and the first line of your notes.
- **The distance stays on the right,** in whole metres, as built. The row stays one dense 22 dp line (rules 5.2, 5.3).
- **Not shown:** payment info (off by default in classic too), the voice level in five steps (speaking or not is what matters at a glance), and blocked people, who stay in Blocked.

**Why.** The place columns answer "who can hear me" and "who is at this event", and a group answers that better than a dot in a column: the answer is where the person is in the list. What changes from second to second (speaking, typing) is what people look for in the list during an event, so it is the mark; what is looked up once (sitting, arrival, age) is in the tooltip. The chat-range group stays first, as the maintainer asked.

**Cost.**

- Four groups instead of two; on a quiet region most are empty and absent, at an event the list is longer by up to two headers.
- Someone in chat range on another parcel is under "Within chat range", not "On this parcel": the place groups are first-fit, not exclusive facts.
- The model's flags have to reach the row's markup (the row today carries only the name, distance, tooltip, friend flag and picture), and the parcel test runs once a second per person.
- People who sorted the classic list by age or arrival have no sort here; the tooltip and the new-account chip are what is left.
- Three more icons on the row to learn, each with its word on pointing.

**Before.** Nearby had two groups, Within chat range and Further away, and each row showed only the picture, the name, the friend icon and the distance; the rest was in the row's tooltip.

---

## 20. Name tags and speech bubbles

**Question.** The tag over every avatar's head is the most-seen piece of interface in the viewer, and it is still classic in both interfaces. How should it look, without losing any of its options and without new work per frame?

**What it is today,** read from `llvoavatar.cpp` (`idleUpdateNameTag`, `idleUpdateNameTagText`, `getNameTagColor`) and `llhudnametag.cpp`:

- **Lines, top to bottom:** a status line in the small font (Away, Do Not Disturb, Auto-Response, Blocked, (Editing Appearance), Loading..., Typing, joined by commas); the group title, small, while group titles are shown; the display name in the normal font, while display names are shown; the user name, small and at 83% of the name's brightness, while user names are shown and the display name is not the default one; the rez state, for debugging. Under RLVa's name restrictions the name is an anonym ("A resident", "This individual"...), with no title, no user name and no friend mark.
- **Colour:** one name colour for everyone (NameTagMatch: white at 50% alpha in the Slipstream skin), tinted by a contact set's or a group's colour. The friend highlight (Show friends, and the skin's friend colour, the logo blue) is switched off in the code, so a friend's tag looks like a stranger's.
- **Surface:** the Rounded_Rect image, NameTagBackground (black) at the chat bubble opacity (50% by default), 8 px of padding a side, at most 298 px wide; every glyph has a 1 px drop shadow.
- **Behaviour:** shown always, for a few seconds or never (the name tag mode), faded past 20 m over 5 m, hidden behind geometry, chat bubbles drawn into it when that is on, and your own tag optional.
- **Drawing:** each tag is one 9-slice quad for its box and one quad per glyph (twice with the shadow), drawn by the inherited HUD text path, laid out again only when its text changes.

**Considered** (board 20, each over a bright sky, the room and a dark busy rug, near and far):

- **Today.** Over a bright ground the 50% box and the 50% text make grey on grey, and over a busy one the text breaks up.
- **A. The kit's type and weights, the classic box and colours.** Inter, the name semibold at 13, the rest at 11. Clearer letters; the contrast problem stays.
- **B. The stream line's surface.** A plate (`#1a212e` at 80%), a solid 1 dp border (`#323b4e`), radius 6, padding 3 by 8 dp, the name in the text colour (`#e8eaed`), semibold; the status, title and user name at 11 in a tag muted colour (`#b9bec4`); no text shadow.
- **C. A soft plate, no box.** Opaque text with the classic 1 px shadow on a feathered dark plate that fades out at its edges.

**Chosen: B** (the design owner, 2026-11-29; boards 20 and 20b; rules 5.1, 6.1, 6.5, 10.1, 10.2, 10.3; decisions 6, 11 and 18). It applies in both interfaces, since one renderer draws the tags for both. The plate was first drawn as the stream line's ink at 92%; the design owner found it too dark (2026-11-29), and it is now `#1a212e` at 80%, with its own lighter text for the tag: the friend blue `#a1c0ec` and the muted `#b9bec4`.

- **It reads over anything.** The plate at 80% keeps the name at 7:1 and the muted text and the friend blue at 4.5:1 even over pure white, as rule 10.2 asks of every surface that carries text, and the stream's lines already look this way, so speech over the world and names over heads are one family.
- **A friend is known at a glance:** the name in the friend blue, with the friend icon after it while Mark friends with an icon is on (rule 6.5; decisions 7 and 18), the same blue as everywhere else. The friend highlight is turned back on, on by default; a contact set's or a group's colour still wins over it.
- **Every option stays,** with its meaning: the display name and user name switches, group titles, the status words, the name tag mode, the fade, chat bubbles, your own tag, contact set and group colours (which tint the name as today), and RLVa's anonyms. The bubble opacity setting still sets the plate's opacity; its default becomes 80%.
- **Speech bubbles are the tag growing upward** (board 20b). With bubbles on, what someone says nearby is drawn on the same surface, with no tail: the tag's own lines stay at the top, and under them, parted by a 1 dp line (`#323b4e`), come the chat lines, oldest first and the newest at the bottom (the design owner, 2026-11-29). The tag's bottom edge stays anchored just above the head, so the whole tag grows upward as lines arrive and the name moves up; nothing covers the avatar. At most four lines, about 240 dp wide; a long line wraps once and then ends with an ellipsis. The newest line is in the text colour and older ones are muted, and each line fades after about 15 seconds, the stream's timing. Typing is three small dots on a line of their own at the bottom of the tag, under the name lines and under any chat lines, in place of the word in the status line; your own tag shows them too (the design owner, 2026-11-29; until then the dots stood in the status line, above the group title). Unchanged: the bubble setting, bubbles for avatars only, the chat and contact set colours of the lines, a shout in semibold (classic bold) and a whisper in italic, and RLVa hiding.
- **Words in sentence case** (rule 4.5): "Do not disturb", "Auto-response", "Editing appearance", "Loading". The strings are shared with classic, so classic's tags change too (below).
- **Drawing.** B is a different 9-slice image (the border baked into it) and different colours on the same draw: one quad and its glyphs per tag, as today. The friend icon is one glyph more on a friend's tag, from the same atlas. Without the shadow each glyph is drawn once instead of twice. No blur: a blur of the world behind each tag would be a new pass per tag, and rule 10.3 calls blur decoration anyway. A and C cost the same as B: a font, or a feathered image. When tags move to a GPU-driven label path (an instance per tag and per glyph, faded on the GPU), each style is already shaped for it: one quad and glyphs, no per-tag geometry.

**Why.** Tags are read in the worst conditions the viewer has: over any colour, at any distance, while moving. A only fixes the letters. C covers the least world and looks lightest, but over a bright, busy ground its plate is not enough, and a plate soft enough to look light is too soft to back text. B is the one style that reads everywhere, and it is a style the kit already has.

**Cost.**

- B covers more of the world than today's half-clear box: in a crowd the tags are dark patches. The opacity setting and the name tag mode remain for anyone who wants less.
- The default opacity changes for everyone who never set it (rule 11.5).
- Tags and bubbles look like the new interface in the classic interface too: one renderer draws them for both (the design owner's choice).
- Inter has to be loaded by the classic font system for tags; the font ships with the new interface already.
- A friend's tag gains a colour and an icon, which some people who never had it may find loud; Show friends turns it off.
- A bubble is darker and more solid than the classic one, and holds four lines where classic kept more while they faded.

**Before.** Tags and bubbles were the classic ones: a black box at 50%, white text at 50% with a 1 px shadow, the friend highlight switched off in the code, typing as the word "Typing" in the tag and dots in the bubble. For part of 2026-11-29 the chat lines were drawn above the name, as classic puts them; the design owner moved them under it, so the name is read first and the newest line sits nearest the avatar. A, the kit's type on the classic box, and C, a soft plate with no box, were drawn on board 20 and not chosen: A kept the contrast problem, and C's plate was too soft to back text over a bright, busy ground.

---

## 21. Contacts and permissions

**Question.** A friendship carries three permissions each way: see when the other is online, find them on the map, edit their objects. Today they are switches on the person card (decision 7), and the classic friends list showed them as columns. The design owner asked for marks at the right of a Contacts row for what a friend can do or lets you do, and for the card to open on a rest of the pointer, so the switches are one move away.

**Considered** (board 21):

- **A. What they let you do, as marks at the right of a friend's row.** A pin: they let you find them on the map. A pencil: they let you edit their objects. Seeing them online needs no mark: the status dot says it.
- **B. Both directions:** A's two marks, a line, then what you let them do: an eye (see you online), the pin and the pencil, five marks in all.
- **C. No marks; the card only** (today). The list stays plain, and nothing in it answers "can I find her on the map".

**Chosen: A** (the design owner, 2026-11-29; rules 2.2, 2.5, 3.6, 4.7, 5.2, 6.1, 7.9, 10.6; decisions 6 and 7), with the marks packed against the right edge.

- **The marks** are 13 dp line icons from the set, in the muted colour, packed against the row's right edge with no empty places: a friend with only the pencil shows the pencil at the far right (the design owner, 2026-11-29). Each says its words on pointing ("Wren lets you find her on the map"; rules 4.7, 6.1). The pencil joins the icon set as Edit objects; the pin is the set's Place.
- **Friends only:** a group's row and a row in Nearby chat have no marks. Offline friends keep theirs, muted with the row.
- **What you let them do stays on the card,** where it can be changed: the three Friendship switches and the line that says what they let you.
- **The card on a rest of the pointer.** Resting on a friend's row for about half a second opens the person card beside the list, level with the row; moving the pointer away, off the row and the card, closes it after the usual grace. A click on the row opens the conversation, unchanged; a click inside the card keeps it open until a click elsewhere or `Esc` (rule 2.7). It does not open while a button is held or during a drag, and takes no keyboard focus (rule 2.5); the keyboard opens it with the row's own key, so pointing is not the only way (rule 2.2).
- **The expanded column** leaves the list less room, and the marks take it from the names, which are cut sooner (board 21, top inset).

**Why.** What a friend lets you do decides what you can do next (find them, help with their build), so it belongs where you look for them; what you let them do is a setting you change rarely, and the card holds it with the switches. Two marks keep the row a list; five, in B, make it a table, and its columns of eyes say nothing for most friends, who all see each other online.

**Cost.**

- Two more icons on a friend's row to learn, and one more icon in the set.
- Names are cut sooner, most with the column expanded.
- A card that opens on a rest can open when the pointer only crosses the list on the way somewhere else; the half second and the grace are the guard.
- The permissions have to be read for every friend in the list, and change live when a friend changes them.
- What you let them do is not visible without opening the card.
- Packed marks do not line up in columns, so a pin and a pencil can stand in the same place on two rows.

**Before.** Friends' permissions were on the person card only. B, which added what you let them do (five marks), was drawn on board 21 and not chosen; a first draft of A kept each mark in a fixed place, with a gap where one was missing.

---

## 22. Outfits: the chooser and Edit outfit

The maintainer's decision of 2026-11-29, as the design owner of this feature (the design owner of the rest was not working on the outfits); written up in this file's format. Built on the window framework of decision 3 as the panels `outfits` and `outfit_editor` (`ssnewuioutfits.cpp`; `doc/newui-windows.md` has the parity per window).

**Question.** The classic Appearance floater (`floater_my_appearance`) is three windows in one: the outfit list with its Wearing tab, the outfit editor, and the wearable editor (shape, skin, clothing), swapped inside one frame. It is behind one of the four default pins (rule 1.4) and is opened many times an evening, mostly to put an outfit on or take one thing off, now and then to work on an outfit. What does the new interface show?

**Considered.**

- **A. Keep the classic floater** (today). Nothing to build; the most used classic surface of play stays, its pages swapping inside one frame.
- **B. One native panel that copies the floater:** its tabs, gear and sort menus, and the outfit editor as a page one level in. Everything classic has, behind a Back; the everyday job shares a panel with the workbench, and the panel is either small and cramped for outfit work or large for a quick change.
- **C. Two panels:** a small outfit chooser for the everyday job, and a temporary Edit outfit window for outfit work, with every tool of the classic floater in one pane; the wearable editor stays classic for now.
- **D. The chooser alone,** outfit work left in the classic floater.

**Chosen: C** (the maintainer, as this feature's design owner, 2026-11-29; rules 1.1, 1.3, 1.4, 2.2, 2.3, 2.9, 2.10, 4.4, 4.5, 5.2, 5.5, 6.1, 6.2, 7.3, 8.1, 8.4, 11.2, 11.4, 11.7; decisions 3, 3.1, 10 and 12).

- **Appearance, the outfit chooser.** "An outfit chooser that switches outfits on one click from your normal list of folders and outfits, with a tab for currently worn so you can take things off individually, and a 'save changes' button to save the outfit you're wearing" (the maintainer). Its title is Appearance, the word of its pin, its command and the classic floater (rule 4.4). Its home is Inventory's (rule 8.1): top right under the top bar, 320 by 480 dp; it docks, folds to its edge tab and is pinned like every panel (decision 3), and the Appearance pin opens it.
  - **Two views as tabs,** Outfits and Wearing, with Edit outfit, a button with its word, at the right of the tabs; one search field under them ("Search outfits", "Search what you wear", rule 4.10).
  - **Outfits** is My Outfits as the inventory holds it, in the classic list's order (folders first with their twists, then the outfits by name, or favourites first: the classic "Sort favorites to top", the same setting). One click on an outfit puts it on in place of what is worn, the classic "Replace current outfit"; a click on a folder folds it. The arrows and the search only choose a row; `Enter` acts on the chosen row (rule 7.3), and `Enter` in the search first chooses the first match. The worn outfit says "worn" in caption, and "worn, changed" once what is worn differs from it (rule 6.1: a word, not a colour).
  - **The right click** gives the classic menus, harm last (rule 8.4): on an outfit Replace current outfit, Add outfit items, Take off outfit items, Edit outfit (the worn one), Save to this outfit, Add to / Remove from favorites, Image…, Rename outfit, then Delete outfit in the bad colour (rule 6.5), asked first, and absent for the worn outfit as in classic (rule 2.10); on a folder New folder…, Save current outfit here…, favourites, Rename folder, then Delete folder; on the list's empty space New folder…, Group outfits into folders by prefix…, Sort favorites to top, Expand all folders, Collapse all folders. `Delete` and `F2` reach Delete and Rename from the keyboard, `Shift+F10` the menu.
  - **Wearing** lists body parts, clothing and attachments, each group under its line with its count (rule 3.2), each row with its type or its attachment point as its caption, attachments by point. While a row is pointed at or chosen, Take off (clothing) or Detach (an attachment), classic's words, shows in its caption's place; `Delete` does it from the keyboard and the right-click menu has it last, so pointing is never the only way (rule 2.2). A body part has none (it can only be replaced), nor has what RLVa locks. The list follows what is worn twice a second.
  - **The footer:** Save changes, the panel's one filled button while it can save what is worn into the worn outfit (rule 5.5), greyed otherwise with its reason on pointing (nothing changed since it was put on, no saved outfit worn, an outfit change under way; rule 6.2); and Save as new… beside it, the classic Save As on the new interface's card.
- **Edit outfit.** "A button to open the bigger 'Outfit Editor' window, which includes all the tools the current outfit window has in a single pane, and be a home for future features as well", "a temporary window used only for doing outfit work" (the maintainer). It opens from the chooser's Edit outfit, from the outfit menu's Edit outfit, and from every classic door to the outfit editor (the Menu's Edit outfit parts…, its own command, which `Ctrl+K` finds by its label). It floats at the top left under the top bar, 940 by 620 dp, is not reopened at login, and is closed when the work is done. One pane of three sections side by side:
  - **Outfits:** the chooser's tree, with New folder… and the section's more button (group by prefix, sort favourites to top, expand and collapse all).
  - **This outfit:** the worn outfit's name and its state (saved, changed, not saved), Save changes, Save as new… and Undo changes (the worn outfit as it was saved); what is worn, grouped as in the chooser, temporary attachments too, each row's Edit and Take off / Detach while it is pointed at or chosen, and on its right click Touch, Edit, Replace (the add list on that wearable type), Create new, Move closer to / further from the body, Show original; the counts of clothing layers and attachments; the more button has Edit shape, Edit physics, Hover height and Create new ›.
  - **Add to outfit:** the wearables not worn, by kind or by wearable type (a fixed choice), with a search; each row's Wear and Add while it is pointed at or chosen (a body part only Wear); New… makes a new wearable of a type and wears it; the more button sorts by name, most recent or type.
  - **A section is one block** of the document and one part of the window's code: a future outfit tool is one more section.
- **The wearable editor stays classic for now.** Edit on a worn wearable, Edit shape, Edit physics and Create new open the classic appearance editor; while it shows, or the camera customises the avatar, every Appearance request is the classic floater's, since classic code switches that floater to its outfit editor to save the wearable being edited.
- **Doors.** Every classic way into the Appearance floater (the pin, the Menu, `Ctrl+K`, a SLURL, classic code) opens the chooser, "Now Wearing" on its Wearing view; the classic outfit editor's doors open Edit outfit. The classic floater is the last row of each panel's where-it-lives menu, "Open classic Appearance", on the page that panel stands for (rule 1.3). The classic interface keeps the classic floater, unchanged.
- **One model, the classic one.** Every action is the call the classic panels make: the appearance manager, the agent's wearables, the classic outfit list's own tree actions (shared, not copied), the classic Save As; the panels write nothing of their own (rule 11.7).

**Why.** Putting an outfit on, or taking one thing off, is the everyday job (rule 1.1): it wants a small panel that docks out of the way and comes back on a click, with the outfits one click from worn. Working on an outfit is occasional and wants room, every tool at once and nothing swapping, and then it is closed: a workbench (decision 10). One panel for both would be either too small for the work or too large for the everyday job, and the classic floater's swapping of three windows in one frame is what makes it hard to learn. Keeping the wearable editor classic for now keeps the first step small without losing anything: it is the classic floater's own page, one click away.

**Cost.**

- Two panels to build and keep up, and the outfit tree is shown in both while Edit outfit is open (rule 8.6); Edit outfit is temporary, and it is where organising happens.
- One click wears: a stray click on another outfit replaces what is worn, unsaved changes included (nothing leaves the inventory, but a changed look has to be rebuilt by hand). The "worn, changed" word is the warning, and Save changes is one click.
- Edit outfit is a workbench and states its exception: it fails rules 2.1 and 1.4 by design (decision 10) and covers the middle of a small window, as something summoned may (rule 2.9).
- The wearable editor is still the classic floater, in classic style, so editing a shape leaves the new interface for a while.
- Row controls show while a row is pointed at or chosen, so a list at rest shows no buttons; the right-click menu and the keys are the other ways.
- Not in the panels yet, one row away in the classic floater: the gallery of outfit pictures (an outfit's picture is set from Image…), choosing several rows at once (take off, detach or wear a selection), the add list's folder view and Shop, an item's favourite and Favorite Wearables, "Show entire outfit in search", sorting Wearing by name or complexity, copying the outfit's list to the clipboard, "Inventory settings…", and the names of temporary attachments (listed by their point).
- The panel says Appearance where it is mostly outfits; "Outfits" was considered and not taken, since the pin, the command and the classic floater all say Appearance (rule 4.4).

**Before.** The Appearance pin and every door opened the classic Appearance floater, in both interfaces.

---

## Decisions of 2026-11-29 and 2026-11-30 (23 and 24)

Two decisions on surfaces the design owner had built and tested in world: the login screen and the item windows. Each is drawn on boards of the same number, from renders of the build. Board 22 is left for decision 22.

---

## 23. The login screen

**Question.** The classic login screen is a web page over a panel of fields, with its own progress screen, and boxes over it for a two-factor code, a certificate, the Terms of Service and grid errors. The interface is chosen in Preferences and applies after a restart. What does the login screen become?

**Considered.**

- **A. One RmlUi card, in the kit, in every interface** (boards 23 to 23d).
- **B. The card in the new interface only,** the classic login screen in classic.
- **C. The classic login screen, restyled.**

**Chosen: A** (the design owner, 2026-11-29; rules 1.3, 2.6, 4.4, 6.1, 9.1; decisions 11 and 12.1).

- **One card in the middle of the screen,** drawn by the new interface's kit before either interface starts, so it is the same whichever is chosen. The first launch asks which interface to use, with two drawings of the same scene (board 23); after that **Modern and Classic are a switch on the card, applied at this login, with no restart.**
- **Saved accounts are one click,** their pictures cached from the last login. Options folds the grid and the start location out inside the card. Errors stay on the card next to the field they are about, the grid's message word for word.
- **Every step is the card or a kit window:** the two-factor code, the grid manager, an unknown certificate and Welcome are steps of the card; the Terms of Service is a kit window; progress replaces the separate progress screen and fades into the world (boards 23b, 23c).
- **No link to the classic login screen.** The classic panel stays only as the model the card drives, and as the fallback if the card cannot start; it is the one new surface without Open classic (decision 12.1).
- **The Flow backdrop:** with Modern chosen, slow light in the kit's purple and blue over the last frame you saw, with a cinematic blur and a little parallax, tuned in a standalone demo; paused when the window loses focus or Reduce motion is on. With Classic chosen the backdrop is muted and still (board 23d). The web splash is dropped.
- **The login Menu** is a button at the top right, the kit's menu as `F10` opens it in play, with a Develop submenu after `Ctrl+Alt+D`. Its Preferences opens the classic window until the window framework is in.
- **The grid's status** is a pill in the corner, a dot and a word from the grid's status feed.

**Why.** The login is the first thing everyone sees, in both interfaces, and asks for only a few things; one card shows them in one place, and a choice of interface that needs a restart is one most people never make. A card in one interface only would leave two login screens to keep, and a restyled classic screen keeps its boxes.

**Cost.**

- Classic users get a login screen drawn by the new interface's kit.
- The card has to carry everything the classic screen and its boxes did, every grid's quirks included; the classic panel is kept as the fallback.
- The backdrop costs a little GPU before login, and none with Reduce motion.
- People who used the classic login screen's link have none.

**Before.** The classic login screen, its web splash and its progress screen, in both interfaces; the interface chosen in Preferences, after a restart.

---

## 24. Item windows

**Question.** Double-clicking an animation, a sound or a gesture in Inventory opens a classic preview, and a picture linked in chat opens in the web browser. What do these windows look like in the new interface?

**Considered.**

- **A. Kit windows that lead with playing or showing the item** (boards 24 to 24c).
- **B. The classic previews,** opened from the new Inventory.

**Chosen: A** (the design owner, 2026-11-29; rules 1.3, 2.6, 4.1, 4.4, 5.5, 8.4; decisions 3 and 12.1). Each window has the anatomy of Settings and Edit: the item's type icon and name in the header, then the more button, pin and close, with Open classic as the menu's last row (decision 12.1).

- **Animation and sound:** Play for everyone and Play just for me, in that order on both, in place of Play Inworld and Play Locally and their captions. The button pressed becomes Stop in the same place; no progress bar. Details replaces Advanced. A sound shows its waveform, and while it plays just for you the playhead moves and a click jumps; Loop just for me says what it loops.
- **Gesture:** the steps in groups that run together, with a wait as the line between groups; Add a step is a short menu; a step opens its settings under it; Remove on pointing and in the step's right-click menu; the trigger, Replace with and the shortcut at the top; Save only once something changed, Active a switch in the footer.
- **A picture from chat** opens in a kit window shaped to the picture, with its size and type, Save to disk and Open in browser.

**Why.** People open these windows to play or see the thing, so that comes first, and the words on the buttons say who will see or hear it, which the classic captions had to explain. A gesture's list drawn the way it runs replaces a sentence about waits nobody could decode.

**Cost.**

- Three windows and the picture viewer to build and keep up beside their classic versions.
- People who know the classic labels have to learn two new ones.

**Before.** The classic previews in both interfaces, and pictures from chat in the browser.

---

## 26. The window anatomy

*Approved by the design owner (2026-11-30); board 26. Stage 1 (People, the gesture window) and stage 2 (the picture window, Profile, Appearance and Edit outfit, Inventory, Chat) are built on it.*

**Question.** Every new window built so far brought its own footer, buttons, search field, list measure and right-click menu, and the maintainer's tool windows run on a second host with its own frame, keys and saved places. Seven button classes do one job, the search field is copied into six documents, menus are built four ways, and `Esc` closes one window and only lets the others go. What is a window made of, so that the next ones (Groups, About Land, the item windows still to come) are assembled, not invented again?

**Considered.**

- **A. One host and one set of parts for every kit window,** the existing windows moved onto them in stages.
- **B. The parts for new windows only,** the existing ones moved when someone next works on them. Two ways of doing everything for weeks.
- **C. Every window able to go out into its own operating-system window.** Each window that goes out carries its own interface renderer and picture atlas, in memory and on the GPU, and few windows are worth it.

**Chosen: A, with going out as each window kind's own choice** (the design owner, 2026-11-30; rules 2.7, 5.2, 5.5, 8.4, 8.5; decision 3; the dialog audit's owner decisions of 2026-11-30).

- **One host.** The new interface's window host takes in the maintainer's (Weather, Pose Studio, Pose Creator; Photo Studio behind a hook of its own): one frame, one way the pointer and keys reach a window, one order, one saved place per window. A window kind says whether it runs in every interface mode, whether it can go out into its own window (today Weather, Pose Studio and Pose Creator), and whether it docks. The maintainer's windows keep today's behaviour: they float, go out and come back, run in every mode, and keep where they were.
- **A window** is a header, a body and, when it has actions, a footer. The header is the title, then where it lives and close (rule 8.5).
- **The footer** is one row, 16 dp in from every edge under a line: on the left either a switch with its label in body text or a short muted caption, then the buttons at the right, the filled one last.
- **Action buttons** are one button: 22 dp high, 12 dp at the sides, at least 64 dp wide, 8 dp apart. The filled accent is the one primary (rule 5.5). An answer that destroys is plain with words in the bad colour and is never the default. The kit's borderless button and the switch stay as they are; they do another job.
- **A question that belongs to a window is asked in that window:** its body dims under the card, which holds only that window, so the rest of the viewer keeps working and the question goes wherever the window goes. Questions with no window behind them stay the centred confirm card, drawn with the same parts. Dialogs put the filled answer last, at the right; notifications (notes, requests) put it first, at the left, as their own convention. `Enter` gives the filled answer and never one that destroys; `Esc` is Cancel and is never dead.
- **The search field** is an icon, the field and a clear button once something is typed. **Lists** use dense 22 dp rows (or 28 dp, chosen by the list) with section rows, all measured one way. **One context menu** opens from a row's More or a right-click, drawn by the window's own document, so it goes with a window that is out on its own. In the main window it may spill past the window's edges onto the screen, as the old menus did (the design owner, 2026-11-30); a window out on its own keeps it inside. It is 190 dp wide unless its rows need more (Profile's Copy shows what each row copies, muted at the right), never taller than the screen (it scrolls), and a row that opens more rows shows them beside it: to the right, or to the left at the screen's edge; where neither side has room, the menu moves over so both fit. Opened from the keyboard, its first row is lit. The clear button and `Esc` empty a search the same way in every window.
- **Tabs or a segmented control:** tabs switch between pages of one thing (Inventory's views); a segmented control filters or changes the mode of one list (People). Settings' sidebar is neither: a long list of pages, kept as it is.
- **`Esc` backs out one level** (rule 2.7): an open menu first (its innermost level first), then a popover of the window's own (Chat's emoji picker, its suggestions), then the typed search, then the field (Chat's empty find bar closes, its contacts go back to the conversation), then the window lets go. It never closes a window; the picture window, which closed on `Esc`, stops doing so.

**Why.** A thing learnt in one window then works in every window, and a new window is a model, a body and the parts around it. The audit found the same question drawn six ways; one set of parts is how it stays fixed. Going out into an operating-system window is worth its memory for few windows, so it is each kind's choice, and because no part assumes it lives in the main window, giving it to another kind later is a switch, not a rewrite.

**Stage 2 notes (2026-11-30).**

- Profile's Discard and Edit outfit's Undo changes ask in the window before they throw edits away (the design owner); with nothing changed they act at once.
- A section's status line inside a window (Edit outfit's counts) is a caption, not a footer: a window has one footer at most.
- The where-it-lives menu (the header's ⋯) stays the viewer's own menu until the host merge: a folded window has no body for the window's menu to open in.

**Cost.**

- Every existing window is touched, in stages: People and the gesture window first, then Inventory, Outfits, Profile, the other item windows, the picture window, Chat, the metric monitors, Weather and Pose Studio, then Settings and Photo Studio.
- The gesture window's buttons shrink from 28 dp to 22 dp, and the action buttons everywhere grow slightly at the sides.
- A window's right-click menu is clipped by its own edge when the window is out on its own.
- Merging the hosts changes the maintainer's code; he is asked first.

**Before.** Each window's own footer and buttons, the search field copied per window, four kinds of menu, and the maintainer's windows on a host of their own.

---

## Engineering notes

Not design choices, and nothing to decide. They are what holds back two decisions, what the place field needs from the build, where board 11 and the build still differ, and one area that is not designed.

- **Own window** (decision 3) works for the native-only windows (#1013, through the classic pop-out). The new interface's panels still need their documents, menus and docking moved to a context per window before they offer the row.
- **#918 on all edges** (decision 13). Until the 3D view shrinks for the side and bottom edges, stretched panels and Full width bars lie over the world, capped at a third of the window.
- **Board 11 and the build.** Where board 11 keeps a rule that the built camera document does not yet follow: the chips and the status pills that are on are drawn in tint and semibold (the build gives a chip an accent border and the pills no tint; rules 5.5, 6.1); the flash chip has its word beside the bolt (the build has the bolt alone; rule 4.7); Photo Studio's section headings and AF-L are in the text colours (the build draws them in accent; rule 5.5); the drive reads "2 s timer" (the build: "2s timer"; rule 4.6); the grid chip reads "Grid: thirds" (the build: "Grid: Thirds"; rule 4.5); the note after a shot reads "Snapshot saved to disk" (the build: "Saved to disk"; decision 13), and it sits level with the row of buttons along the top of the frame, its centre on the chips' centre, 26 dp from the top for a two-line note of 41 dp (the build sets `#saved` 24 dp from the top for its one line, above the row, whose chips sit at 36 dp); and the finder marks carry a dark edge (rule 10.5). Each is a small change to `sscameraview.cpp` or the kit.
- **Camera mode's additions** (decisions 9.1 to 9.4; boards 11 and 11b) are not built. The file size: the picture is encoded before it is saved, so the byte count is known then; a shot in the review needs one field for it (`sscamerareview.cpp`), and `sscameraview.cpp` formats it and compares it with one new setting. The chat line: a block of lines fed by the nearby chat log and one text input in the camera document, where a text input already keeps every key; `Enter` in it sends through nearby chat's own path before the field lets go; and a command `camera_chat`, default `T`, whose press must not also type its character (rule 7.11). Neither changes how the mode hides the interface. Panels: the host hides every other document while camera mode shows (`ssrmluihost.cpp`) and has to let the listed kinds through; camera mode takes every key and click first, so a press on a panel and the keys of its field have to reach the panel; the list of shortcuts the mode lets through gains Inventory; and each listed panel needs a second saved place and the clamp to the band. That last part is the large one, and it exists only with the new interface. Lighting (decision 9.4): rows in the rail that read and write the same personal environment as the classic Personal Lighting window, so the two stay in step; a colour popover in the kit; and Haze horizon and Haze density as two more rows of the rail's Haze section.
- **The place field** (decision 1.1, board 1c). The build has the bubble, its address field and the landmark name search; these are still to do. The field moves into the top bar itself, in the chip's place. The empty list is the favourites and three recent places, not the teleport history. `Enter` takes the highlighted row; today it sends the typed text and no row is highlighted. Region rows need the grid's name lookup, which answers late, so they are added under the rows shown. The star looks only at the Favorites folder (today it is lit for a landmark in any folder), makes or copies a landmark there without the Add landmark window, and removes as decision 1.1 says. `Alt+L` opens the field in the new interface, and the generated Menu then shows no key on Places. Landmarks are not in the command index yet; they join it as a kind of their own, so that `Ctrl+K` finds them.
- **HUDs** are not designed. The direction from the rules is a HUD placed like a panel, with a status chip that exists only while HUDs are worn. It needs a look at what the renderer can do per HUD attachment first.
