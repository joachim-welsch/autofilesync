# TreeViewCrossSelectionTest

Module comment for TreeViewCrossSelectionTest.cpp.

## LinksclickImBaumZeigtDenPfadAufDerAnderenSeite

A left click on a SyncItem's own node in one tree should reveal and select its counterpart
(source<->target) in the other tree, so both sides always point at the same SyncItem - see
MainWindow::find_sync_item() and Canvas::on_selection_changed().

## Trees

Switches to the tree view and looks up both trees; the view is created anew by the switch, so
the pointers are only taken afterwards.

## AuswahlPerTastaturNimmtDieAndereSeiteMit

The arrow keys change the selection without a click. SelectItem() raises the same selection
event, so it stands for them here. Deleting afterwards shows which SyncItem the commands act on:
it used to be the one left selected on the source side.

## ZwischenordnerHebtDieAuswahlDerAnderenSeiteAuf

Two synchronisations, because a folder only has a node of its own where the paths part
(TreeCtrl.md#chains); with one, the sandbox folder would be part of that one's label.

## GleicheQuelleMitZweiZielenTrifftDasGewaehlteZiel

Both items share the source node; only the target tells them apart. Selecting the shared source
again must keep the chosen target (Canvas.md#follow), and the command must act on that pair.

## AuswahlUndZugeklappteOrdnerUeberstehenEineAenderung

Adding and deleting both rebuild the trees (Canvas.md#update). The collapsed folder lies beside
the selected item, since putting the selection back expands the folders above it, and holds two
synchronisations, since it needs a node of its own (TreeCtrl.md#chains).
