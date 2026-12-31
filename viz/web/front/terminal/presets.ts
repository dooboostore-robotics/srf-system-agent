import { t } from 'srf-viz/i18n';
import type { Preset } from './CommandsTerminal.ts';

// 엔진 다시 켜기 (system/command 로: 엔진의 자식 sh 라 $PPID = 엔진): viz/core/terminal_text.hpp 의 RESTART_ENGINE 과 같은 글 (까닭은 거기). 명령줄은 화면에 찍지 않는다 — 토큰이 들 수 있다
const RESTART_ENGINE = "setsid -f bash -c '{ while IFS= read -r -d \"\" e; do export \"$e\"; done; true; } </proc/$1/environ || exit 1; "
  + "p=$1; c=$(mktemp) && cat /proc/$p/cmdline >$c || exit 1; d=$(readlink /proc/$p/cwd); "
  + "l=$(readlink /proc/$p/fd/1); case \"$l\" in /*) ;; *) l=/dev/null ;; esac; sleep 1; kill $p; "
  + "for i in $(seq 50); do readlink /proc/$p/exe >/dev/null || break; sleep 0.2; done; kill -9 $p 2>/dev/null; "
  + "cd \"$d\" && exec <$c && rm -f $c && exec xargs -0 env >\"$l\" 2>&1' bash $PPID </dev/null >/dev/null 2>&1; "
  + "echo \"Engine pid $PPID: stops in 1 s and starts again with the same command\"";
export const PRESETS: Preset[] = [
  { title: t('srf-system-agent.common.network'), cmd: 'ip -br addr' },
  { title: 'WiFi', cmd: 'nmcli -f IN-USE,SSID,SIGNAL,RATE dev wifi 2>/dev/null || iwconfig' },
  { title: t('srf-system-agent.common.disk'), cmd: 'df -h' },
  { title: 'uptime', cmd: 'uptime' },
  { title: t('srf-system-agent.common.restart_the_engine'), cmd: RESTART_ENGINE, oneShot: true, confirm: t('srf-system-agent.common.stops_the_engine_and_starts') },
  { title: t('srf-system-agent.common.reboot'), cmd: 'sudo reboot', confirm: t('srf-system-agent.common.reboots_the_robot_the_terminal') },
  { title: t('srf-system-agent.common.power_off'), cmd: 'sudo shutdown -h now', confirm: t('srf-system-agent.common.turns_the_robot_off_it') },
];
export const SAVE_WARNING = t('srf-system-agent.common.do_not_put_in_passwords');
