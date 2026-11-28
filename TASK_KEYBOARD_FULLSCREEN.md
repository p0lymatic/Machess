# Keyboard board control and fullscreen

User approves/requested keyboard chess input (letters+digits+Enter to select a square and move, or arrows to choose a piece/destination) and fullscreen. Implement as a focused next native UX task, preserve existing GTK2/Hildon design, saved games, approved mandarin icon and selected01 Porcelain mate effect. Do not add unrelated speculative features. Follow AGENTS.md, small tested commits, no push.

## Key input

- While BOARD canvas has focus, support `e2` Enter selecting a square via existing move-selection path; `e4` Enter chooses destination. Accept uppercase/lowercase a–h and1–8. A complete `e2e4` Enter shortcut (optional trailing q/r/b/n promotion) is useful too. Reject malformed/illegal input without mutating board/history/autosave or partially submitting online moves.
- Arrow keys move a clear focus cursor one square in VISUAL screen direction, respecting flipped board; clamp at edges. Enter selects piece or target through same legal input path as pointer. Focus cursor and selected source are visually distinct; cursor shows only when keyboard navigation used. No automatically jumping or making a move merely on typing/arrow press.
- Escape clears current coordinate buffer/selection first; Backspace edits buffer, no destructive undo. Handle Return/keypad Enter if available, normal keyboard case/number modifier behavior. Promotion uses existing native picker reachable by keyboard; don't silently choose a queen when user selected underpromotion.
- Show only short typed coordinate/cursor feedback, not paragraph instructions under buttons. Existing live turn, pending-online move, animation, bot-turn and ended-game guards apply identically. Never permit bot-side moves through keyboard.
- Do not intercept typing in native entries/color fields/file choosers/dialogs; only board-focused events use chess parser. Preserve Tab/ShiftTab GTK navigation and existing post-game REVIEW arrow/Home/End navigation; live board arrows must not hijack review navigation or vice versa. No global key handler swallowing shortcuts or entering moves while a modal is active.

## Fullscreen

- Native gtk_window_fullscreen/unfullscreen, with menu action plus Ctrl+Enter and desktop F11. Accept legacy Hildon F6 if appropriate but don't assume every N900 exposes a physical F6. Expose a reachable pointer/menu way to leave fullscreen too; no trap when hardware keyboard closed.
- Distinguish plain Enter (board select) from Ctrl+Enter (fullscreen). Respect focused dialogs and platform behavior. Escape should not throw away a move or unexpectedly close the app: prioritize clearing coordinate/source; then exit fullscreen when no modal/review-specific cancellation is pending.
- Respond to actual window-state-event, not a guessed bool: compositor may reject fullscreen request. Keep usable menus and layout at800x480 and resized desktop windows. Board can use freed space adaptively but remain square/centered and not overlap player info, moves or coordinates. Don't draw duplicate fake system status chrome.
- Keep user preference in validated config if sensible, independent of saved game. No game state change just from toggling fullscreen or moving cursor. No engine restart on view-only action.

## Verification

Test-first focused parser/cursor state tests for e2 Enter/e4 Enter, e2e4 Enter, malformed input, Backspace/Escape, edge clamp and flipped directions; own-turn/illegal/online pending/bot-side guards; promotion path. Exercise real native GTK key events under Xvfb including focus isolation and review keyboard regression. Test fullscreen request and state handling; if Xvfb without WM can't honor it, say so, use bounded lightweight WM if already available, do not pretend EWMH request proves fullscreen. Cover pointer exit path/config roundtrip and ensure same saved game before/after view-only operations. Existing unit/engine/session/native smoke must remain green. Screenshots demonstrate cursor/typed input/fullscreen where genuinely exercised. Use bounded existing container2CPU/2GiB, no host package/service changes or large downloads. concise native UI, no tutorial boilerplate.

Optional future ideas discussed by parent but NOT authorized for this slice: PGN import/export, offline takeback, move sounds. Don't expand task into these unless parent later explicitly asks.
