---
id: capture
title: Capture an Unreal editor
description: Attach a viewport, Blueprint or Material editor image and verify it before sending.
section: Start here
parent: quickstart
order: 0
revision: 1
previous: quickstart
next: chat-lab
---

## Goal and prerequisites {#prepare}

Goal: send the visible Unreal editor window as an attachment. Open the assistant and the intended Level Editor, Blueprint, Material or other editor window. Use the local demonstration to check attachment handling without an account; use a model that accepts images for actual visual analysis.

## Capture and send {#steps}

```steps
{"items":[{"title":"Activate the editor to show","body":"Click the normal Unreal editor window containing the viewport or graph. Arrange its visible panels as needed.","result":"That window becomes the remembered capture target. Menus and standalone assistant windows are excluded."},{"title":"Stage the image","body":"Return to the assistant and click the image icon immediately before the Settings gear in the bottom status row.","result":"The entire rendered editor window appears in the pending attachment strip. Nothing is sent yet.","troubleshooting":"Activate the intended editor again and repeat. An embedded assistant pane uses its owning editor window."},{"title":"Inspect, then submit","body":"Check the pending image. Remove it if inappropriate. Write your question and explicitly send the message.","result":"The attachment enters the SDK conversation. Open its image viewer to inspect it. The demo returns fixed text; a real model's image support is separate."}]}
```

## What is kept {#storage}

Captures use the conversation's private task directory. Once the SDK snapshots a submitted file, unused staged captures are removed. Pending captures stay until submission, removal or host closure. Original user files, saved histories, exports and integrated Unreal assets are preserved. A capture does not read other desktop applications and does not edit the project.

[Conversation attachments and history](doc:conversations#attachments) · [Wrong capture target](doc:troubleshooting#connection)
