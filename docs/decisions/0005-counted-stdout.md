# Support counted stdout without exposing host handles

`WRITE.COM` needs to emit a counted buffer, not open files, so INT 21h/AH=40h accepts only guest handle 1 and returns DOS error 6 for every other handle. Reject an out-of-segment stdout range before writing, but treat a host write failure as fatal even if some bytes were emitted. The host reports only complete success or failure: inventing a short count could lose bytes, and retrying could duplicate a prefix.
