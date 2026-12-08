# Slipstream interface principles

The rules that Slipstream's new interface is designed and reviewed against, and that anything new added to the classic interface follows too. Each rule has a number and a test that takes under a minute. What was chosen under these rules, why, and at what cost is in `decisions.md`, which also holds the glossary of the terms used here. The 22 boards that draw the rules are in `mockups.html` (images in `boards/`); board numbers here refer to that page. Version 4, 2026-11-23.

## Contents

- [The aim](#the-aim)
- [The short version](#the-short-version)
- The rules: [1. What earns a place](#1-what-earns-a-place), [2. When the interface appears and leaves](#2-when-the-interface-appears-and-leaves), [3. Secondary text](#3-secondary-text), [4. Labels and wording](#4-labels-and-wording), [5. Density and type](#5-density-and-type), [6. State without colour alone](#6-state-without-colour-alone), [7. Keyboard, wheel and mouse](#7-keyboard-wheel-and-mouse), [8. Placement: default homes, fixed order inside](#8-placement-default-homes-fixed-order-inside), [9. Notifications and interruptions](#9-notifications-and-interruptions), [10. Theme and legibility](#10-theme-and-legibility), [11. Adding features without bloat](#11-adding-features-without-bloat)
- [When rules collide](#when-rules-collide)
- [Using this in a PR review](#using-this-in-a-pr-review)
- [Changing these rules](#changing-these-rules)
- [Changes in version 4](#changes-in-version-4)

## The aim

The world is what people came for. The interface helps them act in it, then steps out of the way. Second Life has more features than a screen can hold and people depend on all of them, so the aim is not fewer features but few things visible, everything reachable, nothing lost.

Every feature lives in one of three places:

| Place                            | Holds                                 | Reached by                                            |
| -------------------------------- | ------------------------------------- | ----------------------------------------------------- |
| The visible interface            | What most people use in most sessions | Looking                                               |
| The Menu and the command surface | Every action, window and setting      | Browsing the Menu, or `Ctrl+K` and a few letters      |
| The classic interface            | Every existing layout, unchanged      | One link on each new surface, or the interface switch |

A single-purpose product can say no to a feature. This viewer cannot, so it says no to *showing* it. The classic interface is what makes that safe: nobody has to give anything up.

Two things keep that from becoming a guessing game. Search is a shortcut, never the only door: everything can also be found by browsing. And where things sit is a default, not a law: people move, dock and pin what they use, and the viewer remembers.

Six ideas carry the whole design. The page of boards and `decisions.md` open with the same six, in the same words:

1. **The world comes first.** At rest, only the top bar and the folded tab of the default pin bar are on screen. (1.1, 2.1)
2. **Everything has two doors.** Browse the Menu or search with `Ctrl+K`, and classic is always one link away. (1.2, 1.3, 1.7)
3. **The interface keeps still.** Nothing moves, leaves or takes focus on its own. (2.6, 9.1, 9.8)
4. **One place for each thing.** It shows once, where you would look for it. (8.1, 8.6, 9.2)
5. **One meaning for each sign.** A colour, a label and an icon each mean one thing. (4.4, 6.5, 10.6)
6. **The layout belongs to the person.** Everything has a default home, and whatever they move stays moved. (1.8, 2.3, 8.8)

## The short version

The six ideas above, as twelve lines. The idea each line belongs to is in brackets.

1. The world comes first. In the default layout, at rest, only the top bar and the folded tab of the default pin bar are on screen. (Idea 1)
2. Few things visible, everything reachable, nothing lost. (Ideas 1, 2)
3. Everything has two doors: browse the Menu or search with `Ctrl+K`. Search is never the only door. (Idea 2)
4. A panel lives where its user puts it: docked, floating or in its own window. Controls never leave on a timer. (Ideas 3, 6)
5. A label explains itself. A caption changes a decision or it goes. (Idea 5)
6. Every thing has a default home. The user may move it, and it stays moved. (Ideas 4, 6)
7. Inside a surface the order is fixed: the primary action on the centre line, back first, close last. (Idea 4)
8. No state is shown by colour alone. (Idea 5)
9. The mouse buttons, the wheel and the modifiers mean the same everywhere. A name is a handle: click for the card, right-click for the menu. (Idea 5)
10. Nothing takes focus, nothing shown moves under the pointer, and nothing harmful is one stray click away. (Idea 3)
11. Kit tokens only. Surfaces are opaque enough to read over any world, and their edges never show it. (Idea 1)
12. A new feature starts as a command and earns its place on screen. (Ideas 1, 2)

The numbered rules below make each of these checkable. Each has a test that takes under a minute. A design that fails a test changes, or its PR says why this case is an exception.

## 1. What earns a place

**1.1 Visible.** A control is visible only if a person in their first week needs it for the surface's main job, or it shows state they must see to avoid a mistake (microphone live, messages waiting, a timer running, sitting with no way up).

*Test: name the everyday task that fails without it. No task, not visible.*

**1.2 Menu and command surface.** Everything else that is a real action, window or setting is reachable two ways: by browsing the Menu, and from the command surface (`Ctrl+K`) by its classic name and by plain words.

*Test: type the classic label, then a plain synonym. It is in the first three results both times. Then find it in the Menu with the mouse only.*

**1.3 Classic.** Layouts and duplicates that exist for habit stay in the classic interface. Every new surface links to its classic counterpart from the same place: the last row of a panel's "where it lives" menu (⋯), and the last row of any other menu. Nothing on a panel's face links to classic. A new panel ships when it does the whole job, so its classic counterpart is an occasional door, and someone who prefers the classic interface switches all of it, not one panel (decision 3.1).

*Test: find the link without scrolling. It opens the matching window at the matching tab.*

**1.4 Budgets.** What a design ships with:

- Top bar: the Menu button (its icon alone), the place chip with Home and the favourites star after it, two pins (Map, Upload), the command field and the status area, in the Fit to content bar style (1.8). Settings is the first row of the Menu. Chat is not on the top bar: it opens from `Enter`, the Menu and `Ctrl+K`, and can be pinned by anyone.
- Status area: the chat chip and the bell (each only while something waits), the L$ balance, camera presets, graphics presets, gestures, media, volume, the frame rate and the clock. Parcel, ping and packet loss, and bandwidth are off by default.
- Bottom pin bar: four pins (Speak, Inventory, Appearance, Snapshot), in Fit to content. It starts collapsed, as its edge tab, because Auto-hide bars is on by default: the pins come out while the tab is pointed at, and a click on the tab keeps them out (1.8). The side pin bars start empty; one that gets pins starts the same way.
- A tab of Settings: about 40 rows, on cards; a longer tab is split by its classic headings. Hand-made menu: nine items. Cards waiting for an answer: three. Rows in a list section before "Show N more": six.

Adding one means removing one. The budgets do not limit the user, who may pin more and switch more status parts on (1.8, 2.10), and they do not apply to generated lists (the Menu, all settings).

*Test: count what the design ships with.*

**1.5 One control per setting.** In the new interface a setting has one home. Anywhere else links to it or shows the same component. A surface that shows a setting whose home is elsewhere names that home, in a link at the end of the group that holds it (decision 8.2).

*Test: search the new interface's documents for the setting's name. One control. Where the setting shows a second time, it is the same component and a link there opens its home.*

**1.6 No option without a person.** A new option needs a kind of user who would change it and a default that is right for everyone else. If one value works for everybody, pick it and ship no option.

*Test: the PR names who changes it and why the default cannot serve them.*

**1.7 Search is a shortcut, never the only door.** Whatever the command surface finds can also be reached by browsing: actions in the Menu, windows under Menu, Windows, settings under Menu, Settings, their section and tab. Each search result shows that path.

*Test: pick any search result and follow the path on its row with the mouse only. It leads to the same thing.*

**1.8 What is used often can be pinned, on any edge.** Any Menu item, any whole menu and any window can be pinned to the top bar or to a pin bar on the left, bottom or right edge, and several edges can hold pins at once. A pin bar in the Full width style takes its space from the world view, as a stretched docked panel does (2.4). One preference says whether pin bars fold: Auto-hide bars, a row of Settings, Interface and a switch in the Menu, on by default. On, every pin bar rests as its tab, peeks while pointed at and returns to its tab when the pointer leaves, and stays out once a click on its tab has kept it open. Off, every pin bar is shown, no tab and no grip is drawn, and no bar folds. A pin bar that its user kept open never hides on its own (2.3). The preference is for pin bars only: the top bar is always shown, and a docked panel, a surface someone opened to read or work in, never folds by itself (2.6).

- Pin bars stay slim because they cost world view. A side pin bar is 44 dp wide, icons only, with its pins centred along the edge; the name shows when the pointer rests on a pin. A side pin bar is one column while its pins fit in half the edge's height; then it adds a second column beside the first, and a third, filling each column before the next, nearest the edge first, so adding a pin never moves the others; past three columns its last place is More. With its names switched on it stays one column (decision 17). The bottom pin bar is 28 dp, the height of the top bar, with icon and name in one line, by default on one rounded surface centred on the bottom edge. Its names show while the row fits in half the window's width; past that it shows icons alone, and when they fill that width it grows a second row above the first, then a third, filling each row before the next, so adding a pin never moves the others; past three rows its last place is More (decision 17).
- Each pin bar has, in the right-click menu of any of its pins or of its empty space, a names switch, its bar style and, while Auto-hide bars is on, Keep this bar open.
- Bars cost world view, so every bar, the top bar and each pin bar, has its own bar style, one of three:
  - **Full width**: a solid strip along the whole edge.
  - **Fit to content**, the default for every bar: one slim rounded surface wrapping just the bar's pins, where they were, in the raised surface. A side pin bar's surface is centred on its edge, with the world above and below it. On the top bar each of its three groups is wrapped as a separate pill: the left group (the Menu, the place chip, the top bar pins), the command field on the centre line, which is itself the centre pill, one shape with one radius, and the right group (the status area).
  - **No background**: each button floats on its own small pill of the raised surface. On the top bar the place chip and the status area stay one pill each.

  "Bar style ›" in the right-click menu of a bar's empty space or of any pin gives the three, the current one checked, and under a line "Apply to all bars", which gives every bar that style. The top bar's style is also a row in Menu, Status bar. A bar in Fit to content or No background takes no strip from the world view (2.4), and only its pills are the bar: between them is the world (7.13). Every bar starts in Fit to content because a strip along a whole edge takes world for empty space: the top bar's three groups leave the world showing between them, a side pin bar holds a few icons, and the four bottom pins need about a third of the window's width.
- A pin bar has no line along the world, only its background. (The top bar keeps its bottom line in the Full width style.) Where a side pin bar in the Full width style meets the bottom pin bar in Full width, they make one continuous L: one surface, no seam in the corner. A side pin bar in Fit to content, its default, stops short of the corner.
- Pins move by drag and drop: drag a pin to another bar or edge, or along its bar to reorder. While a pin is dragged, every bar that can take it lights up, an empty edge shows the outline of the bar it would get, and a gap opens where the pin will land. A drag starts only past a small threshold, so a click stays a click.
- A whole pin bar moves the same way: drag its empty space or its grip to another edge (in Fit to content and No background the bar has no empty space, so its grip is the handle). While it is dragged, the edges that can take it light up as for a pin. Dropped on an empty edge, the bar moves there with its pins and its switches. Dropped on an edge that already holds a pin bar, its pins are added to the end of that bar, in their order, and take that bar's switches and style. A single pin still drags alone. A pin bar goes to the left, bottom or right edge; the top bar takes pins one at a time. The top bar does not move by drag: its place is fixed (8.8). A press on a bar's empty space belongs to the bar (7.13), and the drag starts only past the same small threshold, so neither a press nor a drag there is taken for a click into the world behind.
- Right-click a pin, or a bar's empty space, for the same moves as a menu (move the pin to the top bar or to an edge, move the whole bar to another edge, switch its bar's names, keep the bar open, choose its bar style, unpin). The menu is the precise way and the keyboard way.
- While Auto-hide bars is on, every pin bar, the bottom one included, collapses. While the pointer is on an open bar, a grip shows on the bar's inner edge, inside the bar's own shape: a pill 3 by 24 dp. One click on it folds the bar, and nothing is drawn beside the bar. A collapsed bar is its edge tab: a short raised tab flush with the screen edge, 88 dp long and 12 dp deep, centred on where the bar sits, with rounded corners toward the world and the same grip mark in it. On a side edge it is the same tab turned. Nothing else of the bar shows, whatever its bar style. One click on it brings the bar back. At rest an open bar shows no handle (2.1), and the grip does not show while a mouse button is held, during a drag or in mouselook (2.5). Each bar remembers its state. "Keep this bar open" in the right-click menu of any pin keeps a bar or folds it, as the click on the tab and the click on the grip do, and the Menu's Auto-hide bars switch does every bar at once (2.3), so pointing is never the only way (2.2).
- A collapsed bar peeks. Resting the pointer on its tab for 150 ms opens the bar beside the tab, over the world (2.4), and the bar goes back to its tab 300 ms after the pointer leaves it. The 150 ms rest stops a pointer that only passes the edge from opening the bar. The 300 ms grace stops the bar vanishing when the pointer slips off it on the way to a pin. A peeking bar does not close while a pin on it is held, a menu from it is open or the microphone is live from it (2.5), and one click on the tab brings the bar back for good.
- A pin that opens a panel can open it on pointing: Open panel on pointing, a switch per pin in the pin's right-click menu, off by default. With it on, resting the pointer on the pin slides the panel out beside the pin, and a click on the pin keeps it (2.3). A pin that runs an action has no such row (2.10).
- The Add slot ends a pin bar ("+ Add" on the bottom pin bar, "+" on a side pin bar) only while the pointer is on that bar. It is not a pin: it is not on screen at rest (2.1) and does not count against the four bottom pins (1.4). On a bar in Fit to content the surface grows at its end to hold it, and the pins do not move. Pins are also added from the Menu, from the command surface and by dragging, so pointing is never the only way (2.2).
- The defaults are the two top bar pins and the four bottom pins of 1.4, and a new account's bottom pin bar starts collapsed, as its tab at the bottom centre. The first time, a hint just above the tab says where the pins are ("Your buttons are here. Point at the tab to show them, click to keep them open."). It shows once, for a hint's eight seconds (3.5), and Menu, Help has it again. Someone whose classic toolbars were customised gets those instead of the bottom four, edge for edge, the first time.
- Pins are on the 4.7 list because the user chose each one, so they know what it is. Pins belong to the user, not to the design.

*Test: drag Appearance to the left edge and Build to the bottom edge, then move one back with the right-click menu. Both pin bars are there after logging in again, the left bar is one slim surface round its pins in the middle of the edge and the bottom bar one surface round its pins at the bottom centre (Fit to content, the default), no pin bar draws a line, the world view runs under every bar, and no Add slot shows until the pointer is on a bar. At rest no bar shows a handle. Point at the left bar: its grip shows on its inner edge, inside the bar, and nothing is drawn beside it. Point at the bottom pin bar: the grip shows on its top edge. Click it and log in again: the bar is still a tab. Switch Auto-hide bars off and on in the Menu: every bar is shown, with no tab and no grip, then every bar that was not kept open is a tab again. Rest the pointer on the collapsed bottom bar's tab: the bar opens over the world and the world does not move. Move away: a moment later the bar is a tab again. Choose Keep this bar open in a pin's right-click menu: the bar stays, as after a click on its tab. With a new account, log in: the bottom pin bar is a tab, and the hint shows once. From Bar style, set the top bar to Full width and the bottom pin bar to No background: the top bar becomes a strip with its bottom line and takes that strip from the world view, its three groups stay where they were, each bottom pin floats on its own pill, and every pin is still readable. Choose Full width on any bar, then Apply to all bars: every bar is Full width, and the left bar runs the whole edge and meets the bottom bar in one L with no seam. Drag the left pin bar by its empty space to the bottom edge: its pins join the end of the bottom bar in their order, and nothing in the world reacted to the press.*

## 2. When the interface appears and leaves

**2.1 At rest the world is clear.** In the default layout, with nothing happening and the pointer still, a mode shows only its anchors: the top bar and the folded tab of the default pin bar during play, the shutter in camera mode. While the avatar sits or flies, the Stand up or Stop flying pill is one of the anchors. It rides on the bottom pin bar's edge: 8 dp above the folded tab, and 8 dp above the bar while the bar is out, moving with the bar's own motion. Nothing else moves it. What the user pinned, docked or opened stays, because they asked for it. Stream lines are messages, not controls: they show while someone talks nearby, in play and in camera mode, and fade (2.6).

*Test: with the default layout, screenshot after 20 idle seconds. Anything else on screen is a defect.*

**2.2 Called by click, key or edge.** A surface opens by a click, by a key, or, where that is switched on, by resting the pointer on its pin or on a collapsed bar's tab. Every surface has at least the click and the key. Hover is never the only way.

*Test: open and close it with the mouse only, then with the keyboard only.*

**2.3 Three placements, the user's choice.** A panel is docked in an edge or a corner, floating over the world, or in its own window. A docked panel sits at its own size, sized to what it holds, and is resized from its free edges and its free corner; dragging a free edge to the screen edge stretches it to the full height or width of that edge, and dragging it back gives it a size again. Two panels docked at one spot share it as tabs (8.7). A panel is docked by dragging it by its header against an edge or into a corner: the spot it will take lights up as a snap preview before the pointer lets go, and let go anywhere else it floats. The "where it lives" menu docks it too, as the keyboard and exact way. The placement is remembered across sessions. A placement that cannot be offered yet is shown greyed with its reason (6.2), not hidden.

A panel that should come out only while it is pointed at is pinned (1.8), and its pin's Open panel on pointing switch is turned on. Then resting the pointer on the pin for 150 ms slides the panel out beside the pin, at its own size and over the world, and it leaves 300 ms after the pointer has left the panel and the pin. Its size is remembered and changes from its free edges while it is out. A click on the pin opens the panel for good, in the place it lives, as a click on any pin does. There is no pull-out placement and no tab on the screen edge.

A panel docked to a side edge and any pin bar, the bottom one included, can also be collapsed. Collapsed, both are the same shape, the edge tab: 88 dp long and 12 dp deep, flush with the screen edge and centred on where the bar or panel was, a raised surface with rounded corners toward the world and one grip mark in it, 24 by 3 dp. The tab takes the pointer 4 dp beyond its drawn shape on each free side. One click on it brings the bar or panel back. Open, neither shows a tab. While the pointer is on the bar or panel, a grip shows on its inner edge, inside its own shape: a pill 3 by 24 dp. One click on it folds the bar or panel away, and the world gets the room back. An open bar or panel shows no handle at rest. A docked panel is resized from its free edges, the inner one included: a click on the grip collapses, and a drag from the edge resizes.

The same action is in a menu, so pointing is never the only way (2.2): "Keep this bar open" in a pin's right-click menu, "Collapse to the edge" in the "where it lives" menu of a panel docked to a side edge, and the Menu's Auto-hide bars switch, which is the one preference for every pin bar (1.8). A panel's collapse is manual and stays until clicked again. Whether a bar is kept open is remembered per bar, and a panel's collapse per edge. An edge tab carries only its grip, no icon and no name, so it is not taken for a pin. A panel docked at the bottom does not collapse.

A collapsed pin bar peeks from its tab (1.8). It uses the timing of a pin that opens its panel on pointing: the bar opens beside the tab after the pointer rests on it for 150 ms, lies over the world, and goes back to the tab 300 ms after the pointer leaves the bar and the tab. Peeking does not end the collapse; a click on the tab does, and brings the bar back for good. A collapsed panel does not peek: a panel that should come out when pointed at is pinned, with Open panel on pointing on.

*Test: dock a panel by dragging it into a corner (the corner lights up before you let go), then put a panel in each placement from its menu, collapse one docked to a side edge by the grip on its inner edge, and collapse the bottom pin bar the same way. No tab is drawn beside an open bar or panel. Log in again: each is where and as you left it, and each collapsed one is the same short tab with the same grip. Rest the pointer on a collapsed tab: the bar comes out; a collapsed panel's tab answers only a click. Pin a panel and switch on Open panel on pointing: rest on the pin, and the panel comes out beside it at its own size; move away and it goes; click the pin and it stays. No edge shows a mark for it. Drag a docked panel's free edge to the screen edge: it stretches to the full height, and dragged back it has a size again.*

**2.4 Only a stretched panel takes space; the rest float.** A floating panel, a panel docked at its own size and a panel out on pointing lie over the world. A docked panel stretched to the full height of a side edge narrows the world view, so the avatar stays in the middle of what is left. A docked panel is at most half the window, and stretching one on a side edge is refused when it would leave less than 320 dp of world. Bars cost world view the same way: a bar in the Full width style takes its strip from the world view, and in the Fit to content and No background styles (1.8) its surfaces lie over the world and the world view runs under them. Every bar starts in Fit to content, so by default no bar takes a strip. Nothing docked covers the top bar: a docked panel starts under it, whatever its style.

*Test: dock a panel at its own size: the world does not move. Stretch it to the full height of its edge: the avatar moves to the centre of the free area. Float it again: the avatar moves back.*

**2.5 What opens on pointing never grabs.** A hover-opened surface takes no keyboard focus, never moves the camera, and does not open while a mouse button is held or in mouselook. It does not leave while a button pressed on it is held, a menu opened from it is open, or the microphone is live from it.

*Test: orbit the camera across a screen edge. Nothing opens. On a peeking pin bar, hold Speak and move the pointer off the bar: the bar stays out until Speak is released.*

**2.6 Controls do not leave on a timer.** Messages (stream lines, notes, hints) fade on their own. A panel or a bar leaves only because the user dismissed it or moved off a panel or a pin bar that was out on pointing (2.3). A pin bar that starts collapsed and peeks is no exception: it shows only while its tab or the bar itself is pointed at, the 300 ms only waits to be sure the pointer has left, and once a click has opened it, it stays until a click folds it.

*Test: open a panel and wait a minute. It is still there.*

**2.7 `Esc` backs out one level.** Popover, then field, then mode. `Esc` in a field leaves it and lets its panel go with it: the panel is no longer the active one and the next `Esc` is the world's, as in the classic chat bar (`Esc` leaves it, the next resets the camera). A panel active with no field typing (a row clicked) lets go on `Esc` the same way. `Esc` never closes a panel; its close button and its command do. Nothing else is bound to `Esc` on a surface.

*Test: from the deepest state, press `Esc` until nothing is left. Each press backs out one level: a popover closes, the field gives up the keyboard, the panel stops being the active one and stays open, a mode ends.*

**2.8 Leaving puts everything back.** A mode restores exactly what it hid or changed for its own use.

*Test: enter and leave. The before and after screenshots match.*

**2.9 Nothing opens over the centre by itself.** Panels open docked, or where the user last put them, and popovers open from their control. Only the command surface, a dialog that confirms the user's own click, and a panel the user moved there use the middle of the screen.

*Test: nothing the user did not summon or place there covers the middle third.*

**2.10 What cannot apply is absent.** A control that has no effect in the current state, for anyone, is not shown. A fallback has an effect (the Blinn-Phong textures under a PBR material are what viewers without PBR see), so it is never hidden: it stays one click away, and its preview shows while it is on (6.4). A control that is unavailable for a reason the user can fix is shown disabled with the reason on hover.

The status area is a deliberate exception: its parts are glanced at or used all evening, so the ones shown by default (1.4) stay visible whatever their state. The bell and the chat chip are not exceptions: each exists only while something waits, the bell while a card waits for an answer and the chat chip while a conversation that wrote to you is unread. The other parts (parcel, ping and packet loss, bandwidth) are off by default and switch on in Menu, Status bar.

*Test: change the state (JPEG to PNG): the quality control goes away, it is not greyed out.*

## 3. Secondary text

**3.1 Three kinds only.** Secondary text is about its own row and is one of three kinds, or in a search result a fourth: the row's **value** (the state of its one control), a **consequence** (what choosing it costs, publishes or cannot undo), its **latest content** (the newest line of a conversation), or, in a search result, its **place** (1.7).

*Test: name the kind of each caption. If none fits, delete it.*

**3.2 Containers do not summarise their children.** A section, folder or group never shows hand-picked values from inside it. It may show a count that needs no judgement: unread, changed from the default, total, matches.

*Test: could two engineers disagree about what this caption should say? Then it is a summary. Remove it.*

**3.3 A caption must change a decision.** If nobody would choose or expect differently without it, delete it.

*Test: remove it in the mock-up and say what was lost.*

**3.4 One line.** One caption per row at most, caption size, muted, cut with an ellipsis, never wrapped.

*Test: resize the panel to its minimum width. No caption wraps.*

**3.5 Explanations are not interface.** How a control works belongs in its tooltip and in a hint that shows for eight seconds when it first matters (entering a mode, a message arriving, a new account's first login) and again on request. Panels and menus carry no instructions. One exception, in Settings: a card of settings may have one footnote under it, in the caption size and at most two lines, that says in plain words what its settings do or what a choice costs. It never says how a control works, and it is not a row's caption (3.4).

*Test: no sentence in a panel or menu explains a standard control.*

**3.6 A tooltip opens at what it explains** (centred over or beside its control, never in the middle of the screen), after a short rest (0.3 s), and is laid out, not a paragraph: the name, one line on what it does, the range or scale with its two ends, and the key. Rows of a grid each have their own.

*Test: hover a control near each screen edge and in each row of a grid. The tip sits by the control and stays on screen.*

## 4. Labels and wording

**4.1 A label is understood on its own.** Someone who has never used the feature can say what the control does from the label. A label that needs its tooltip is renamed.

*Test: show the label without its surroundings to someone outside the project.*

**4.2 Verbs for actions, nouns for places, values for state.** "Save to disk", "Inventory", "256 m". An action starts with its verb.

*Test: read the label aloud after "This will" (action), "This opens" (place) or "This is" (state).*

**4.3 Say what the user gets, not the mechanism.** "Share to my profile feed", not "Profile". "Upscaling" with the vendor's name as the value.

*Test: the label still makes sense if the implementation changes.*

**4.4 One word per thing, and classic's word unless it fails 4.1.** The fixed words: Menu, Chat, Nearby chat, Contacts, People, Groups, Inventory, Map, Snapshot, Camera mode, Controls, Settings (the new panel), Preferences (the classic window), Block (a person), Mute (an object), and On / Quiet / Off for a group's chat. The generated Menu keeps the classic labels as they are.

*Test: search the strings for a second word for the same thing.*

**4.5 Sentence case.** No capitals for emphasis, no trailing colon, no exclamation mark. An ellipsis only on a control that asks for more before it acts. (Classic labels shown as they are, in the generated Menu and in the command surface, are exempt. The generated rows of Settings are not: the index carries each classic label and group name in sentence case, with "and" for "&" and without the trailing colon.)

*Test: read the strings. Only names and first words are capitalised.*

**4.6 Numbers carry their unit** and no more digits than the control steps by, in tabular figures. A notation that names itself (1920 × 1080, f/2.8) counts as a unit. Linden dollars are written with "L$" against the number, no space: L$10, L$1,250.

*Test: every number on the surface has a unit, or is a count or a plain ratio.*

**4.7 Icons accompany words.** A button may be an icon alone only for: close, back, search, more, pin, help, step arrows and drag handles; the Menu button, the hamburger icon (≡) always at the far left of the top bar, a universal symbol that people recognise from phone apps even when they do not know its name, which says "Menu (F10)" on pointing; the classic status icons in the status area (camera presets, graphics presets, gestures, media, volume, the bell) and the chat chip, a speech bubble with its count; Home and the favourites star after the place chip; pins on a side pin bar and its Add slot, and a bottom pin bar's pins once their names no longer fit (1.8); the reset arrow that stands in for the changed dot on a row of Settings while the row is pointed at; and the rows of the Chat panel's column, which by default shows pictures alone and gives each row's name on pointing. Pins are on the list because the user chose each one. The reset arrow is on it because it shows only on a row that was changed, in the place of that row's dot, and its tooltip says what it resets to ("Reset to 256 m"). The column's rows are on it because each picture is the person or group the row opens, the same picture as everywhere else; Contacts and Nearby chat have only their icons to go by, so their tooltips must always be there. Each of these says its name when the pointer rests on it. Everything else has a visible label.

*Test: list the icon-only buttons. Each is on that list and has its name on hover.*

**4.8 Domain terms stay where the domain is the point.** Camera mode says f/2.8 and ISO and puts the plain word under it. Everywhere else the plain word comes first.

*Test: a term of art appears only with its plain word next to it.*

**4.9 Errors say what happened and what to do next,** in one line, without blame. The viewer shows the error; it never changes the user's content to make the error go away.

*Test: the message names the thing and the next step.*

**4.10 A placeholder names the field.** A field's placeholder says what the field is for ("Message nearby", "Message Wren Halloway", "Filter friends and groups"), not a suggested sentence, and it is drawn in the muted text colour, never the body colour, so an empty field never looks filled.

*Test: empty every field on the surface. Each reads as a label in the muted colour, and the first character typed shows in the body colour.*

## 5. Density and type

**5.1 Four sizes, two weights.** 11 caption, 13 body, 15 title, 20 display. Regular (400) and semibold (600). Nothing else; strong text is semibold, never bold.

*Test: list the font sizes and weights in the stylesheet.*

**5.2 Spacing in steps of 4** (2 inside a control). Six heights: 16 key cap, 20 chip and segment, 22 control and dense row, 28 row, bar and tab, 32 row that holds a control, large button or search field, 44 two-line item and side pin. All sizes are in dp (density-independent pixels) and follow the UI scale. A long list of people or things (People, Contacts, Inventory) uses the dense row; the list chooses it, not the user, and there is no density setting.

*Test: measure three gaps and three heights at two UI scales. The rows of People, Contacts and Inventory are 22.*

**5.3 A list row is one line.** Two lines only in a menu of at most five choices that differ in consequence, and in a search result of Settings, whose second line is its place.

*Test: no list has rows of two heights.*

**5.4 Radius by role, and nested corners are concentric.** 6 for rows and controls, 14 for popovers and menus, 16 for panels and cards. A pill is half its height. A profile picture is round, everywhere it appears. Nested rounded shapes are concentric: the inner radius equals the outer radius minus the inset between them (never negative; square inside when the inset is larger than the radius). So a 22 dp button 3 dp inside a 14 dp pill has radius 11, a row 6 dp inside a menu has 8, a segment 2 dp inside a 6 dp segmented control has 4, and a control 10 dp inside a panel or card has 6. A card set inside a panel, as the cards of Settings are, follows the same sum: 10 dp inside the panel, it has 6, not 16. A field that sits in a bar's place is that bar's shape, not a field inside a pill.

*Test: each radius matches its role. For every rounded shape inside another, outer radius minus inset equals inner radius.*

**5.5 One accent, four jobs.** A filled accent button is the one primary action of a surface. Accent tint is the current selection. Accent fills the "on" part of a control (toggle, slider, count). Accent text is a link. Never decoration. An inline action (Reset changed, Back to PBR, "Search all residents…") is a link, so it is underlined. A search match is semibold in the text colour, and the kind of a search result is muted. A state that is on is a pill in tint and semibold (6.1), never accent text or an accent border.

*Test: count accent-filled buttons per surface. Zero or one. Every accent word is an underlined link.*

**5.6 Nothing is stretched to fill.** A control is as wide as its content, or shares a fixed width with its mirror partners.

*Test: no control holds more empty space than its padding.*

## 6. State without colour alone

**6.1 Every state has a second cue:** a shape, a weight, a position or a word.

| State                                                          | Cues                                                           |
| -------------------------------------------------------------- | -------------------------------------------------------------- |
| Selected                                                       | tint and semibold                                              |
| A mode setting that is on (focus lock, a timer, depth preview) | a pill with its name, in tint and semibold, while it is on     |
| On / off                                                       | knob position; a word where there is room                      |
| Messages for you                                               | a count on the row, the picture and the chat chip              |
| A group has news                                               | a dot                                                          |
| Mention                                                        | "@" before the count                                           |
| Quiet                                                          | crossed bell and muted name                                    |
| Online / offline                                               | filled dot / ring (on a profile picture, at its corner)        |
| A friend, where people are listed or shown                     | the friend colour; the icon too when Mark friends with an icon is on (exception: the hover card says Friend) |
| Changed from the default                                       | dot before the label                                           |
| Said by an object                                              | object icon (and its chat colour)                              |
| An emote                                                       | italic (and its chat colour)                                   |
| A system line                                                  | its "Second Life:" prefix or its wording (and its chat colour) |

*Test: view the screen in greyscale. Every state is still readable.*

**6.2 Disabled** is dimmed, not focusable, and says why on hover.

*Test: hover each disabled control.*

**6.3 Counts are for what addresses the user** (messages to them, mentions, offers) and stop at 99+. Ambient activity gets a dot, never a number.

*Test: no badge counts group chatter or object chat.*

**6.4 What is switched on and easy to forget stays in view.** A toggle whose effect is not obvious in the picture (focus lock, a held depth preview, a timer, burst or bracket, a fallback preview) shows a named pill while it is on, in one place beside the help button or in the panel's header. A key that switches it shows the change there at once.

*Test: switch each such toggle on by its key with the controls hidden. A pill names it; switch it off and the pill goes.*

**6.5 Colour is a vocabulary.** A text colour always means its one thing, on every surface, and never carries it alone:

| Colour                | Means                                                                                                  | Also shown by                            |
| --------------------- | ------------------------------------------------------------------------------------------------------ | ---------------------------------------- |
| Text colour, semibold | a person's or a group's name (chat, the stream, cards, the person card, People and Contacts rows, notes); in the chat log and the stream, a friend's too | semibold weight; it is a handle (7.9)    |
| Blue, semibold        | a friend's name where people are listed or shown (the Chat panel's conversations, Contacts, People, cards, notes), never in the chat log or the stream | the hover card, which says "Friend"; the friend icon right after the name too while Mark friends with an icon is on |
| Amber                 | an object: its name and what it says (stream, chat, script dialogs, object cards)                      | the object icon                          |
| Green                 | an emote                                                                                               | italic                                   |
| Grey                  | a system line (online, offline, region, "Second Life:" notices)                                        | its "Second Life:" prefix or its wording |
| Plain text colour     | your own lines                                                                                         | the name "You"                           |
| Good / warn / bad     | a status value (the frame rate, shown by default; ping and packet loss, when shown); the frame rate has a fourth, blue band above good, from 60 fps, in its own colour, not the accent | the number is always shown               |
| Bad (red), on an action's label | an action that destroys: it removes, deletes or blocks, or puts defaults back over what the user set (Block, Remove friend, Leave group, Delete, Clear Cache, Delete transcripts, Restore defaults, Reset the layout), in a menu or in Settings. Report destroys nothing and stays in the text colour | its verb, its place (the last group of a menu, or a card of its own), and the question it asks or the Undo it offers |
| Accent, underlined    | a link                                                                                                 | the underline                            |

A friend's name is the one coloured name where people are listed, so friends stand out at a glance; everyone else's is in the text colour. The chat log and the stream mark nobody: there people read what is said, and a card is one click away. The friend colour is the logo's blue, the colour of a friend's name tag over their head, and the accent is the logo's purple (decision 18); purple, blue and the frame rate's blue band keep apart by hue and by their second cues, and the friend's blue keeps more than 8:1 contrast in both themes. It is the one colour that may show alone on a face, the exception to "never carries it alone": friends are the friend colour alone by default, and the hover card says Friend. The friend icon (a person with a tick, from the icon set of 10.6) follows the name everywhere the colour is, name tags included, while the accessibility setting Mark friends with an icon is on (off by default). A system line stays grey as a whole.

The colours named in the table are the defaults. The rows that have a classic chat colour setting are read from it (the same settings the classic interface uses): objects, system lines, and chat text, your own and other people's. So a person's own colours carry over everywhere these appear. Names, friends' names, emotes, links and status values have no classic setting and stay kit tokens.

*Test: find each colour on three surfaces. It means the same thing each time, and in greyscale its second cue still says it.*

## 7. Keyboard, wheel and mouse

**7.1 Everything visible is reachable by keyboard,** in reading order, with a visible focus ring.

*Test: `Tab` through the surface without the mouse.*

**7.2 World keys stay with the world.** Movement and camera keys are never taken by a surface unless a text field has focus.

*Test: walk while a panel is open.*

**7.3 `Enter` is the mode's primary action.** Chat in play, the shutter in camera mode, the highlighted row in a list. Where a mode gives `Enter` to something else, chat gets a key of its own: `T` opens the chat line in camera mode.

*Test: press `Enter` in each mode.*

**7.4 A surface shows the keys it answers to,** read from the current bindings: in tooltips always, in the hint for its eight seconds, and in the footer of a surface that is driven from the keyboard (the command surface, search results). All bindings change in one place.

*Test: rebind a key. The hint and the tooltip change.*

**7.5 The wheel acts on what is under the pointer.** Over a value on a surface that does not scroll, it steps that value. In a scrolling list it only scrolls. Over the world it always belongs to the camera (in or out, as in play), in every mode and state. A value is turned by pointing at it or with a modifier, never by a wheel that silently changed jobs.

*Test: scroll a settings list with the pointer passing over sliders. No value changes.*

**7.6 A wheel change is shown where the user is looking:** in the value's cell, or in a readout beside the anchor when the cell is hidden.

*Test: turn the wheel with the controls hidden. The new value appears.*

**7.7 Modifiers mean the same everywhere.** `Shift` is the second or coarser step. `Ctrl` is zoom or scale. `Alt` is the camera.

*Test: compare a mode's modifier table with play's.*

**7.8 Mouse buttons mean the same everywhere.** Left acts on what is under the pointer. Right opens the menu for the current context; right-drag turns the view. Middle is voice. A mode may narrow a meaning. It may not swap one.

*Test: compare a mode's mouse table with play's.*

**7.9 A name is a handle.** Wherever a person's or a group's name appears (a chat line, a message, a card, a list of people, contacts or groups), a click opens their card and a right-click opens their menu. In a list of chats a row is a conversation: a click opens it and a right-click gives the same menu.

*Test: click and right-click one name in the stream, in a chat and in the friends list. The same card and the same menu each time.*

**7.10 A mode owns the keys it binds, and nothing opens unseen.** A key bound to a mode's command is the mode's, with a menu open or not; it never falls through to gestures. Only a field being typed in keeps its keys. A shortcut that would open or act on a surface the mode hides does nothing; those that act on the world, the avatar or the camera keep working. A mode may let a short, named list of panels through, each by its key from play and from the mode's own Menu; camera mode does, with Inventory first. Help is `F1` in every mode that hides the interface (it does not depend on the keyboard layout).

*Test: in the mode, press each of its keys with a menu open, and `Ctrl+P`. Each does its job or nothing; nothing opens behind the mode and no sound plays.*

**7.11 One press, one action.** A key that reaches the viewer twice (`Enter`: the key, then its character) acts once. A held key's repeats never confirm anything (a card that opens under a held `Enter` stays open). A control hidden since it was clicked never fires again from the keyboard. A key that opens a field does not also type its own character into it (`T` and camera mode's chat line).

*Test: press `T`, type a line and press `Enter`: the line starts without a "t", it is sent, and no shot is taken. Press `Enter` in a field, on a card and with nothing open; hold `Enter` while shooting to a destination that asks. One action each, and the card waits.*

**7.12 Every step forward has a step back.** A value that a click steps forward also steps back (a second arrow, the wheel, `Shift`-click), and every changed value can be reset to its default from where it is shown.

*Test: step each stepped value forward three times, then back to where it was, without opening anything else.*

**7.13 A surface takes every press on it.** A press anywhere on the top bar, a pin bar, the status area, a panel or a card, its background and gaps included, belongs to that surface. Nothing passes through to the world: no click selects, sits on or touches an object behind the interface. A press on a pin bar's empty space that moves past a small threshold drags the whole bar (1.8); one that does not move does nothing. A bar in the Fit to content or No background style is only its pills: between them is the world.

*Test: click the empty background of the top bar and of each pin bar, and between two pins, standing next to a chair. Nothing in the world reacts.*

## 8. Placement: default homes, fixed order inside

Where a surface sits on screen is a default the user can change (8.1, 8.8). How a surface is arranged inside is not (8.3 to 8.5).

**8.1 Default homes.** Each kind of thing starts in one place, so a new user finds it and a design does not scatter it. The user may move it (8.8).

| Thing                                                    | Default home                                                                   |
| -------------------------------------------------------- | ------------------------------------------------------------------------------ |
| Menu, place chip, Map, Upload                            | top bar, left                                                                  |
| Command field                                            | top bar, centre                                                                |
| Status area, with the chat chip and the bell             | top bar, right                                                                 |
| Settings (the way in)                                    | the Menu, first row; `Ctrl+P`                                                  |
| Default pin bar (Speak, Inventory, Appearance, Snapshot) | bottom edge                                                                    |
| Stand up / Stop flying pill                              | bottom-centre, 8 dp above the bottom pin bar or its folded tab                 |
| Chat panel (conversations, Contacts, Nearby chat)        | bottom-left, floating; once opened it stays open until closed                  |
| People                                                   | top-left under the top bar, floating                                           |
| Inventory, Settings, tools                               | right edge, docked at their own size                                           |
| Appearance (the outfit chooser)                          | top right, under the top bar, at its own size, as Inventory (decision 22)      |
| Edit outfit, a workbench                                 | floating, top left under the top bar; closed when the work is done (decision 22) |
| Words (the stream): nearby chat, "X is online"           | bottom-left of the world view; to the right of the Chat panel while it is open |
| Decisions (cards): offers, requests, group notices       | top-right, under the top bar                                                   |
| Script dialogs                                           | top-right, in the card column, in arrival order with the cards                 |
| Note about your own action                               | top-centre, under the top bar                                                  |
| A panel opened in camera mode                            | floating, inside the band the Photo Studio rail keeps to                       |
| A mode's primary action                                  | bottom-centre                                                                  |
| Hints                                                    | touching what they explain: above the camera bar, under the stream             |
| Link to the classic counterpart                          | last row of a panel's "where it lives" menu (⋯), last row of a menu           |

*Test: a new element starts in its row's home, or the PR adds a row.*

**8.2 By default a top bar button sits on the side where its panel opens.**

*Test: in the default layout Upload is left and its list opens under it, on the left. Settings, which docks right, opens from the Menu and `Ctrl+P`, not from the top bar. The chat chip is the exception: it belongs to the status area, which reports what waits, and it opens the Chat panel in its own home, bottom left.*

**8.3 Bars are built around their centre.** The primary control is on the screen's centre line, whatever is pinned either side of it. In the default layout the groups either side are close to mirror images in width.

*Test: the primary control's centre is at half the window width, within a pixel.*

**8.4 Actions in order of likelihood; harm takes two steps.** The most likely action is first, is the default for `Enter`, and is the only one that may be filled. The way out is last. An action that hurts someone or cannot be undone (Block, Report, Remove friend, Leave group, Delete) is never on a surface's face and never appears because the pointer is over something. It sits in the last group of a menu the user opened on purpose, by a right-click or the more button, and the note that follows it offers Undo where undoing is possible. One that destroys has its label in the bad colour (6.5); Report, which destroys nothing, does not. In Settings an action that deletes data (Clear Cache, Delete transcripts) is a row of its own, alone on its card, with its label in the bad colour (6.5). It is on its section's page or under Advanced, never on the root and never filled, and it asks before it acts (decision 8).

*Test: list what one click can do on the surface: nothing on the list hurts anyone or is lost for good. Point at everything: nothing harmful appears.*

**8.5 Back first, close last.** Back is the first item of a bar, and of a panel that is one level in. Every panel header ends with the same two buttons: where it lives, then close. A docked panel stays until it is closed. `Esc` does back, never close (2.7).

*Test: every panel header ends with the same two buttons in the same order.*

**8.6 A thing is shown in one place at a time.** A conversation open in the Chat panel does not also scroll in the stream; the stream is nearby chat for when the panel is not showing it. A notification without buttons is a line in the stream or a note, never both. A request that waits for an answer is a card behind the Chat panel's Requests row and is counted on the chat chip; it is never also a card top right or a number on the bell. There is one Chat panel: in the new interface the classic conversations window never opens beside it, from a saved layout or anywhere else.

*Test: show Nearby chat in the Chat panel. The stream stops; switch to another chat and they come back. Log in with a layout that had the classic window open: it stays closed.*

**8.7 One panel showing per spot.** Panels docked at the same spot, an edge or a corner, share it as tabs. To see two side by side, float one or dock it at another spot.

*Test: drag People and then Settings into the top-left corner. One shows; the other is a tab.*

**8.8 The layout belongs to the user.** Every panel, the stream, the cards, the script dialogs and the pin bars can be moved (drag the header, the handle or the bar, or use its menu). The top bar keeps its place, at the top of the window or, where the build allows it, at the bottom; it is not dragged. Panels can also be resized, and docked by dragging them against an edge or into a corner (2.3). Everything stays where it was put, across sessions. "Reset the layout" restores the defaults.

*Test: move three things and log in again: they are where you left them. Reset the layout: they are back.*

**8.9 A door opens what it names.** A command, key or menu item that names a view (Friends, Nearby, Groups, Contacts) opens the panel on that view. One that names only the panel opens its last view, and the first time its default view (People: Nearby).

*Test: open People from `Ctrl+A` (nearby), then from Friends. Each opens on the view it named.*

## 9. Notifications and interruptions

**9.1 Nothing takes the keyboard or the pointer from the user.**

*Test: type a chat line while offers arrive. Every keystroke lands in the line.*

**9.2 Three levels, three treatments.**

| Level             | Examples                                                            | Treatment                                                                                                                                                                                         |
| ----------------- | ------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Needs your answer | offer, request, invitation, permission; group notice, script dialog | a request (the first four) is a card in the Chat panel, behind its Requests row, counted on the chat chip; a group notice or a script dialog is a card top-right; each stays until answered |
| Addressed to you  | message, mention, payment                                           | in a conversation (message, mention): a count on its row, its picture and the chat chip, and a sound, no line over the world unless the user turns that on; otherwise (payment): one line in the stream |
| Ambient           | group chatter, object chat, a friend coming online                  | object chat and "X is online" are lines in the stream and nowhere else; group chatter is a dot on its own row                                                                                     |

A note about your own action ("Snapshot saved to disk") shows top-centre and fades. It may carry a second line of facts in caption size, as camera mode's note carries the picture's size. Notes never count on the bell.

*Test: name the level. The treatment matches. A friend comes online: one stream line, no note.*

**9.3 Bursts fold.** The same sender and kind become one card with a count. Past three cards the rest wait behind "N more", the last row of the column. The bell counts every card waiting top right, those shown and those behind "N more" (script dialogs are not counted, and requests are counted on the chat chip), and opens the same list. Everything that arrived while offline is one line with one action.

*Test: ten offers in a second give at most three cards and one counter.*

**9.4 A fast stream pauses for attention.** Pointing at it or scrolling it freezes it, and a pill counts what arrived. Only rapid repeats fold: the same line from the same person or object becomes one line with a count.

*Test: point at a busy stream. It stops moving, and no line has vanished.*

**9.5 A mode that hides the interface holds notifications** and shows one count. Nearby chat is not held: it shows as the stream, as in play.

*Test: receive an offer in camera mode. No card; a count; the card is there after leaving. Someone speaks nearby: one stream line.*

**9.6 Objects speak too.** What an object says shows by default like any other line, marked with an object icon. A noisy object is silenced from its own menu (Mute this object), never by a filter that is on by default.

*Test: in the default setup a vendor's "your item is ready" line is visible.*

**9.7 A script dialog is a card that can move.** A dialog from an object (llDialog and its kin) opens top-right in the card column, below whatever is already there (9.8), never centred and never docked out of sight. It names the object and its owner, has a drag handle and a close button (close ignores it), and puts Mute and Report behind its more button. It takes no focus. Dragged elsewhere, it leaves the column and stays where it was put (8.8).

*Test: touch an object that asks. The dialog appears below what the column already shows; drag it away and close it; nothing else on screen moved.*

**9.8 The column keeps still.** Cards and script dialogs share the top-right column in the order they arrived. A new one goes below what is already shown, and nothing that is shown moves to make room for it: an open dialog is never pushed down by a newer card, because a dialog usually answers the person's own click and a shift under the pointer causes wrong clicks (9.1). When an item closes, the ones below slide up only after a short pause, and never while the pointer is over the column.

*Test: touch an object that asks, then receive two offers: the dialog stays where it opened and the cards appear under it. Answer the top item and keep the pointer on the column: nothing moves until the pointer has left.*

## 10. Theme and legibility

**10.1 Kit tokens only.** No literal colour, radius or font size in a document. A missing token is added to the kit, for both themes. The colours of 6.5 that come from the viewer's chat colour settings are read from those settings, not from the theme, so a person's colours carry over.

*Test: search the documents for colour literals and pixel font sizes.*

**10.2 Text is always readable.** Every surface that carries text is mostly opaque with a blur behind it: the top bar, pin bars, docked panels and stream lines at 92% (`#10151e` in the dark theme, the logo's ink), raised surfaces such as cards, menus and floating panels at 94% (`#19202d`). Text keeps WCAG AA (4.5:1) over the worst world behind it. There is no text outline. Borders are a solid tint of their surface (the line composited over the surface colour), never see-through, so no world colour shows in an edge.

*Test: screenshot over a white wall, a black one and a bright coloured one. Every edge is the same colour each time.*

**10.3 Blur is decoration, never backing. No box shadows.** Depth comes from the scrim and the raised surface. The blur stays inside a surface's background and never reaches its border.

*Test: turn the blur off. Nothing becomes harder to read.*

**10.4 Dark and light, every time.**

*Test: the PR has both screenshots.*

**10.5 Marks drawn on the world** (grid, level, focus box) are not in the photo, use their own fixed tokens instead of the theme's, and carry a dark edge so they read on any picture.

*Test: view the marks over a bright sky.*

**10.6 One icon set.** The interface has one set of line icons, the set drawn on the boards (24-unit grid, round caps and joins). A thing has the same drawing everywhere it appears: top bar, status area, pins, menus, cards. A classic bitmap is used only where the set has no icon yet, and that gap is a defect to close. The whole set, each icon with its name and its use, is in the appendix "The icon set" at the end of `mockups.html`; an icon that no board shows (a command's, a parcel mark's) is drawn there.

*Test: find Inventory on the bottom pin bar, in the command surface and in a pin's menu. The same drawing each time.*

## 11. Adding features without bloat

**11.1 Commands first.** A new feature ships as commands in the Menu and the command surface, and as settings. It gets more visible interface when it passes 1.1.

*Test: the feature is fully usable from the Menu and from the command surface before any panel exists.*

**11.2 One panel type.** A feature's interface is a panel, or one of the smaller surfaces: popover, card, menu, stream line, note, mode. Where a panel lives (an edge, floating, its own window) is the user's choice, made through the same header on every panel. A feature does not ship its own window frame or its own placement rules. A new surface type needs the design owner's agreement.

*Test: name the type. If it is a panel, it works in all three placements.*

**11.3 Generated before hand-made.** A list that can come from the command index (the Menu, every setting of a section, search results) is generated. Only everyday layers are laid out by hand.

*Test: no hand-built panel lists more than the budget in 1.4.*

**11.4 Replace, do not add.** A new panel takes a classic window's place when it does the window's main job at least as well. Until then every way of opening that window opens the classic one. There is no per-window switch back.

*Test: the main job, done both ways, takes no more steps in the new one.*

**11.5 Defaults are design.** Changing a default gets the same review as changing the interface.

*Test: the PR says who is affected.*

**11.6 Remove one.** A PR that touches a surface removes something nobody needed from it, or says it looked and found nothing.

*Test: the PR description has a "removed" line.*

**11.7 One model, two views.** The classic interface stays, so a feature can have two front ends. Its logic and data live in a model that knows no interface (as the command index, the inventory rows and the nearby chat log do); the classic window and the new panel only present it and call its actions. No feature logic in a window, classic or new. The new interface is built on its own toolkit end to end: its panels, their frames and their placement are new-kit, never classic windows dressed up, so the two interfaces cannot break each other.

*Test: delete the new panel; the feature still works in classic. Delete the classic window; the model still compiles and its tests pass.*

## When rules collide

Legibility and focus (9.1, 10.2) win. Then nothing lost and nothing behind search alone (1.2, 1.3, 1.7). Then the user's layout over the default homes (8.8 over 8.1, and over 2.1 for what they pinned, docked or opened). Then the clear world (2.1). Then the fixed order inside surfaces (8.3 to 8.5). Taste comes last.

## Using this in a PR review

Answer each with yes, no or not applicable. A "no" needs a fix or a written exception.

1. **Tier.** Is the everyday task named for each new visible control (1.1)? Is everything else in the command surface under its classic name and in the Menu (1.2, 1.7)? Is the classic link in place (1.3)?
2. **Budget.** Are the surface's counts within 1.4?
3. **Rest.** With the default layout, after 20 idle seconds, are only the top bar and the default pin bar's tab on screen (2.1)?
4. **Reach.** Does it work with the mouse only and with the keyboard only (2.2, 7.1)? Does `Esc` back out one level (2.7)?
5. **Space.** Does the panel work docked, floating and in its own window, can one docked to a side edge collapse, and is the placement remembered (2.3, 8.8)? Does every pin bar show its grip on pointing and no handle at rest (1.8)? Does a docked panel sit at its own size, and does only a stretched one take space (2.4)? Is the centre free unless the user chose otherwise (2.9)?
6. **Text.** Is every caption a value, a consequence or latest content, and does it change a decision (3.1 to 3.3)? Do labels pass the stranger test (4.1)? Sentence case (4.5)?
7. **Icons.** Are icon-only buttons on the list (4.7)? Are they from the one icon set (10.6)?
8. **Type and tokens.** Only 11 / 13 / 15 / 20, regular and semibold, kit tokens, sizes in dp (5.1, 5.2, 10.1)? At most one filled accent button (5.5)?
9. **Greyscale and colour.** Is every state readable without colour (6.1)? Does each text colour mean its one thing (6.5)?
10. **Wheel and mouse.** Does the wheel change values only on surfaces that do not scroll, and never over the world (7.5)? Are mouse and modifier meanings unchanged (7.7, 7.8)? Does every step forward have a step back (7.12)?
11. **Placement.** Does each element start in its default home (8.1)? Is a bar's primary control on the centre line (8.3)? Are actions in order, with nothing harmful on the face or on hover (8.4)? Does the panel header end with the two buttons (8.5)? Does each door open the view it names (8.9)?
12. **Names.** Does every person's and group's name open the card on a click and the menu on a right-click (7.9)?
13. **Interruptions.** Does nothing take focus (9.1)? Are level and folding right (9.2, 9.3)? Is each notice shown in one place only (8.6)? Do object lines show (9.6)? Do script dialogs open in the card column, move and close (9.7)? Does nothing shown in the column move for a newcomer, or under the pointer (9.8)?
14. **Legibility.** Dark and light screenshots over white, black and a bright colour, with no world colour in any edge (10.2, 10.4)?
15. **Removal.** What did this PR remove (11.6)?
16. **Keys in a mode.** Does the mode take every key it binds, with nothing opening unseen and one action per press (7.10, 7.11)? Do tooltips open at their control (3.6)? Does each forgettable toggle show while on (6.4)?
17. **Presses.** Does every press on the surface's background stay on the surface (7.13)?

## Changing these rules

A rule changes by a PR to this file that shows the case the rule gets wrong. Until then the rule holds, including for the people who wrote it.

## Changes in version 4

The first fourteen steps were on 2026-11-22 or 2026-11-23, the fifteenth on 2026-11-26. The decisions behind them, with their reasons, are in `decisions.md`.

- **After the first in-game test of the new interface.** Changed: 1.4, 1.8, 2.1, 2.3, 2.10, 4.7, 5.1, 5.2, 5.4, 6.1, 8.1, 8.6, 9.2, 10.1, 10.2, 10.3. Added: 6.5, 7.13, 8.9, 9.7, 10.6. All other rule numbers are unchanged from version 3.
- **Later decisions the same day.** Changed: 1.3, 1.4, 1.7, 1.8, 2.3, 2.4, 2.5, 2.6, 2.10, 4.6, 4.7, 5.2, 5.4, 5.5, 6.1, 6.5, 7.13, 8.1, 8.2, 8.5, 8.7, 8.8, 9.2, 9.3, 9.7, the short version and items 5 and 13 of the PR checklist; 2.4 and 8.7 were renamed. Added: 4.10 (a placeholder names the field), 9.8 (the column keeps still). No rule was renumbered.
- **When Settings took in all of classic Preferences.** Changed: 1.5 (a surface that shows a setting names its home), 4.5 (generated Settings rows keep classic labels), 8.4 (where an action that deletes sits in Settings). No rule was added or renumbered.
- **When Settings was redrawn as a list of sections and pages of cards, and an open panel got its own grip.** Changed: 1.4 (the budget is seven settings on a section page, before Advanced), 1.7 (the path to a setting ends at Advanced), 2.3 (an open docked panel shows a grip inside its shape and no strip; collapsed, it is still the edge strip), 3.1 (a search result may show its place), 3.5 (a card of settings may have one footnote), 5.3 (a search result of Settings is two lines), 5.4 (a card inside a panel is concentric with it), 6.5 (the bad colour also marks an action that deletes), 8.4 (in Settings such an action is a row of its own). No rule was added or renumbered.
- **By the design owner's answers on Settings.** Changed: 1.8 and 2.3 (an open pin bar folds by a grip inside its own shape, as an open panel does; the edge strip is the collapsed state only), 6.5 (the bad colour marks every action that destroys, in a menu or in Settings; Report is not one, Reset the layout is), 8.4 (says so). No rule was added or renumbered.
- **By the design owner's decision to fold pull-out into pins.** Changed: 1.8 (a pin can open its panel on pointing; the bar's switch is named Open bar on pointing), 2.2, 2.3 (three placements; no pull-out and no tab; what keep it open does), 2.4, 2.5 (renamed: what opens on pointing never grabs), 2.6, 4.5 (the generated rows of Settings are in sentence case), 4.7 (the pull-out tab leaves the list), the test of 11.2 and item 5 of the PR checklist. No rule was added or renumbered.
- **When keep it open left the panel header.** Changed: 2.3 (the button's paragraph is gone) and 8.5 (a header ends with two buttons, where it lives and close; a docked panel stays until it is closed), with its test and the PR checklist. No rule was added or renumbered.
- **When Reset became the changed dot.** Changed: 4.7 (the reset arrow of a changed Settings row may be an icon alone). No rule was added or renumbered.
- **By the design owner's decision, after talking with the maintainer, that pin bars start collapsed (2026-11-23).** Changed: the first of the six ideas and 2.1 (at rest the default pin bar is its folded strip), 1.4 and 1.8 (a new account's bottom pin bar starts collapsed with Open bar on pointing on by default, and a side bar that gets pins starts the same way; the first-login hint), 2.3 (the peek is on by default), 2.6 (says that the peek is not a bar hiding by itself), 3.5 (a first login is a moment for a hint), and item 3 of the PR checklist. No rule was added or renumbered.
- **By the maintainer's proposal, taken by the design owner: one preference, Auto-hide bars (2026-11-23).** Changed: 1.4, 1.8 and 2.3 (Auto-hide bars, on by default, says whether pin bars fold; it takes the place of the per-bar switch Open bar on pointing, of Collapse this bar and of the Menu's Hide pin bars; a pin's menu has Keep this bar open; the preference is for pin bars only). No rule was added or renumbered.
- **By the design owner's review of board 1: the folded state is a short tab (2026-11-23).** Changed: 1.8 and 2.3 (a collapsed bar or panel is its edge tab, 88 by 12 dp, centred on where it sits, in place of a strip as long as the bar; the grip mark is 24 by 3 dp everywhere), and the word in the first of the six ideas, 1.4, 2.1, 2.2, 2.6 and the PR checklist. No rule was added or renumbered.
- **By the design owner's follow-up on the Stand up pill (2026-11-23).** Changed: 2.1 and the table of 8.1 (the pill sits 8 dp above the folded tab and rides up on the bottom pin bar's edge when the bar comes out). No rule was added or renumbered.
- **By the design owner's decision on where requests live (2026-11-23).** Changed: 8.6, the table of 9.2 and 9.3 (a request is a card in the Chat panel, behind its Requests row, counted on the chat chip and never top right; cards top right are group notices, other notices with a button and script dialogs, and the bell counts those). No rule was added or renumbered.
- **By the design owner's decisions on camera mode: the file size, the chat line and panels (2026-11-23).** Changed: 2.1 (stream lines are messages, in camera mode too), 7.3 (chat has its own key in camera mode), 7.10 (a mode may let a named list of panels through), 7.11 (a key that opens a field does not type its own character), the table of 8.1 (panels opened in camera mode), 9.2 (a note may have a second line) and 9.5 (nearby chat is not held). No rule was added or renumbered.
- **By the design owner's decision that `Esc` never closes a panel (2026-11-26).** Changed: 2.7 (at the panel level `Esc` lets the panel go, as it unfocuses a classic floater; the panel stays open) with its test, and 8.5 (`Esc` does back, never close). No rule was added or renumbered.
- **By the design owner's decisions of 2026-11-28 (decisions 14, 16, 17, 18 and 19).** Changed: 1.4 and 4.7 (Home and the favourites star are bar buttons after the place chip), 1.8 (a side pin bar grows into a grid), 6.5 (a friend's name is blue, the accent is purple, and the frame rate has a blue band of its own). No rule was added or renumbered.
- **By the design owner's follow-up on the bottom pin bar (2026-11-29, decision 17).** Changed: 1.8 (the bottom pin bar drops its names past half the window's width and grows up to three rows) and 4.7 (a bottom pin bar's pins are icons alone once their names no longer fit). No rule was added or renumbered.
- **By the maintainer's decision on outfits, as that feature's design owner (2026-11-29, decision 22).** Changed: the table of 8.1 (Appearance, the outfit chooser, and Edit outfit). No rule was added or renumbered.
- **By the design owner's decision on the friend icon (2026-11-29).** Changed: 6.1 and 6.5 (friends are the friend colour alone by default, and the hover card says Friend; the friend icon is the setting Mark friends with an icon, off by default). No rule was added or renumbered.
- **By the design owner's decision to keep the maintainer's Settings and fix it (2026-11-28, decision 8).** Changed: 1.4 (a tab of Settings holds about 40 rows on cards; a longer tab is split by its classic headings) and 1.7 (a setting's path ends at its section and tab). No rule was added or renumbered.
