# SyncTemplateDialog

Module comment for SyncTemplateDialog.h / SyncTemplateDialog.cpp.

## SyncTemplateDialog

"What should happen?" and two folders: the shortest way to a working synchronisation for
someone who does not yet know what the options mean. What it creates is an ordinary item that
can be edited like any other. The counterpart for phones is PhoneTemplatesDialog.md.

## templates

Three cases cover what people set up between two folders, each with the settings a cautious
user would want: a backup keeps earlier versions - five per file, so the target does not grow
without bound (Generations.md) - and deletes nothing; a mirror deletes in the target what left
the source, into the recycle bin; two folders kept the same are two-way with conflict copies
and move tracking. All three compare by time and size, which is quick on large trees, take
changes at once and otherwise look once a minute.

## sync_template_item

Builds the item without the dialog, so tests can check the settings of each template. No item
for a missing folder or for source and target being the same folder.

## unique_name

The name is made from the template and the source folder's name and numbered if taken: the
name is the key of a synchronisation.

## on_ok

The source has to exist; the target may not exist yet, since a pass creates it. Anything else
is said in a message and the dialog stays open.
