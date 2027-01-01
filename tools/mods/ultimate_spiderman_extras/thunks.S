/* where the game's code goes to the C and back */
.intel_syntax noprefix
.text
.globl t_lens, t_ground, t_dist, t_play, t_move, t_label, t_value, t_next, t_next6, t_cross, t_open, t_city1, t_city2, t_hudc, t_huda, t_scene, t_world, t_ask, nodevt, st
.set st, 0x4E6218
/* in place of "comiss xmm1,[0x488B54]" at 0xB53A0 */
t_lens:
  pushad
  sub esp,0x50
  movups [esp],xmm1
  movups [esp+0x10],xmm4
  movups [esp+0x20],xmm5
  movups [esp+0x30],xmm6
  movups [esp+0x40],xmm7
  mov edx,[ebp+8]
  mov ecx,[esp]
  mov eax,edi
  call tick
  movups xmm1,[esp]
  movups xmm4,[esp+0x10]
  movups xmm5,[esp+0x20]
  movups xmm6,[esp+0x30]
  movups xmm7,[esp+0x40]
  add esp,0x50
  popad
  comiss xmm1,ds:[0x488B54]
  ret
/* the heights of the view over the hero's horizon when he is neither on a wall nor in the air */
t_ground:
  movss xmm4,ds:[c_high]
  movss xmm3,ds:[c_low]
  ret
/* "mulss xmm0,[2.25]" at 0xAF197 */
t_dist:
  push eax
  push ecx
  push edx
  sub esp,0x50
  movups [esp],xmm0
  movups [esp+0x10],xmm1
  movups [esp+0x20],xmm2
  movups [esp+0x30],xmm3
  movups [esp+0x40],xmm4
  call distk
  movups xmm0,[esp]
  movups xmm1,[esp+0x10]
  movups xmm2,[esp+0x20]
  movups xmm3,[esp+0x30]
  movups xmm4,[esp+0x40]
  add esp,0x50
  mulss xmm0,ds:[d_by+eax*4]
  pop edx
  pop ecx
  pop eax
  ret
/* +0x40 and +0x44 of the tables of the walk and run's movers: the clip's speed (an argument), the way it makes */
t_play:
  push ecx
  push 0
  push ecx
  call runf
  add esp,8
  pop ecx
  fmul dword ptr [esp+4]
  fstp dword ptr [esp+4]
  push 0x9F030
  ret
t_move:
  push ecx
  mov eax,0x9EFB0
  call eax
  pop ecx
  push 1
  push ecx
  call runf
  add esp,8
  fmulp st(1),st
  ret
/* the options page */
t_label:
  mov ds:[0x507320],edx
  push ecx
  push edx
  mov edx,[ecx+8]
  mov eax,ebx
  call label
  pop edx
  pop ecx
  ret
t_value:
  and eax,0xFF
  push eax
  call value
  pop ecx
  test eax,eax
  jnz 1f
  mov eax,ecx
  mov ecx,0x1DCB03
  cmp eax,6
  je 2f
  mov ecx,0x1DCA79
2: jmp ecx
1: ret
t_next:
  push eax
  push ecx
  xor edx,edx
  cmp dword ptr [esp+8],0x1DCF26
  sete dl
  call next
  test eax,eax
  pop ecx
  pop eax
  jnz 1b
  push esi
  mov esi,ecx
  push 0x1DCB5D
  ret
t_next6:
  cmp eax,6
  jne 1f
  cmp byte ptr ds:[PAGE],0
  jne 1f
  push 0x1DCD2D
  ret
1: push 0x1DCD81
  ret
t_cross:
  mov eax,[ebp+0x158]
  cmp eax,6
  jne 1f
  cmp byte ptr ds:[PAGE],0
  je 1f
  mov ah,1
1: ret
t_open:
  mov eax,ebx
  call opened
  mov edi,2
  ret
/* the city's limits: the walk over the lists of boxes ends before the city's own */
t_city1:
  push eax
  mov eax,0x5159A8
  cmp byte ptr ds:[CITY_],1
  jne 1f
  mov al,0x98
1: cmp ecx,eax
  pop eax
  ret
t_city2:
  push ecx
  mov ecx,0x5159AC
  cmp byte ptr ds:[CITY_],1
  jne 1f
  mov cl,0x9C
1: cmp eax,ecx
  pop ecx
  ret
/* the indicators: as RENDER_FE_UI says, and not when hidden here, unless the game is paused */
t_hudc:
  mov cl,[eax+0x94]
  push eax
  call hudoff
  jne 1f
  mov cl,0
1: pop eax
  ret
t_huda:
  mov al,[ecx+0x94]
  push eax
  call hudoff
  pop eax
  jne 1f
  mov al,0
1: ret
hudoff:
  cmp byte ptr ds:[HUD_],1
  jne 1f
  mov eax,ds:[0x507844]
  cmp byte ptr [eax+0x16C],0
1: ret
/* the world's picture is about to be closed (nglListEndScene) */
t_scene:
  pushad
  call scene
  popad
  push 0x2FE140
  ret
/* a world starts (-1 in the options keeps the present time of day), or a script or a scene asks for one */
t_world:
  mov ecx,ds:[0x51812C]
  cmp dword ptr [ecx+0x280],-1
  je 1f
t_ask:
  mov eax,[esp+4]
  cmp eax,4
  jae 2f
  inc eax
  mov ds:[0x50784A],al
1: call timek
  test eax,eax
  jz 2f
  movzx eax,byte ptr ds:[tod+eax]
  mov [esp+4],eax
2: push 0x13D00
  ret
.section .rodata
.globl c_behind,c_down,c_hero,c_enemy,c_zoom0,c_zoom1,c_stick,c_curve,d_by
.balign 4
nodevt: .long draw, 0xFE8B0
c_high: .float 0.85
c_low: .float 0.17
c_behind: .float 0.22
c_down: .float -0.75
c_hero: .float 0.93
c_enemy: .float 0.915
c_zoom0: .float 1.05
c_zoom1: .float 1.4
c_stick: .float 0.15
c_curve: .float 0.45
d_by: .float 2.1, 1.7, 2.5
.section .note.GNU-stack,"",%progbits
