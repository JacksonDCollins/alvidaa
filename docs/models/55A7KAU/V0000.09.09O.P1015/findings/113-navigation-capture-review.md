# Navigation-only screenshot trial: capture acknowledgment gap

The operator explicitly authorized automated navigation inputs and screenshots
while away. An isolated implementation uses only the inherited private control
pipe and a finite Dock → Apps-shortcut → Apps sequence. It blocks ordinary
physical UI input, launches, source/settings actions, speech, preference writes,
and settings-adapter installation. It has not been imported or deployed.

Independent read-only review found a P2 evidence defect: 22-second screenshot
holds did not require host capture acknowledgments. A delayed host reader could
capture a later view or restored stock screen, receive successful subprocess
exit statuses, and still pass acceptance. The host assertions also admitted a
completed result with zero positive capture receipts.

The reviewer reproduced both cases using the real navigation controller and
Python final assertions. Its 36 host tests passed; passing tests did not cover
this timing gap. No additional findings were reported within the reviewed scope.
Target linking, rendering, screenshot transport, and recovery were not exercised.

## Required correction before TV execution

- Each capture phase must receive a bounded positive host acknowledgment tied to
  its request, generation, step, and expected displayed view.
- Keep native ownership and that view while awaiting capture; a timer alone must
  neither advance navigation nor complete acceptance.
- Reject missing, late, failed, duplicated, or wrong-phase acknowledgments.
- Require both validated image receipts, remote acceptance, and verified recovery.
- Treat a minimum displayed revision honestly; it is not an exact pixel-frame ID
  when artwork/clock redraws continue.
- Recheck the renderer memory floor before controls and capture acceptance.
- Test delayed readers and absent receipts by executing the protocol paths.

The fix is being implemented in the isolated snapshot, including a minimal
navigation-only post-upload acknowledgment extension to the bootstrap transport.
Ordinary status, interactive, and Plex paths must remain unchanged. No TV settings
or application launches are authorized by this test mode.
