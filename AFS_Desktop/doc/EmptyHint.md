# EmptyHint

Module comment for EmptyHint.h / EmptyHint.cpp.

## EmptyHint

What the main window shows instead of the list, the table or the tree while there is no
synchronisation yet (MainWindow.md#empty_hint): a white area would leave a new user guessing
where to start. It says what a synchronisation is and offers the two ways to make one - from
scratch and from a template - as buttons, the commands of the File menu. The text is wrapped to
a readable width and the block is centred in the window.

## drop

A folder or file dropped on the hint starts a new synchronisation with it as the source, as on
the list and the table (ViewCommands.md#request_new_sync); the hint says so.
