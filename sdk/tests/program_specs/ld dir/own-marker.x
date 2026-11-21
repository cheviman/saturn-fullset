/*
 * Name:         own-marker.x
 * Description:  Included by own.x: .marker at 0x06018000. ld finds it only in the folders searched before
 *               own.x's -T, so it says the script's folder was put there.
 * Version:      0.1.0
 * Created:      21-11-2026
 * Modified:     21-11-2026
 * Author:       Sebastian Toyos
 */

  .marker 0x06018000 :
  {
     KEEP (*(.marker))
  }
