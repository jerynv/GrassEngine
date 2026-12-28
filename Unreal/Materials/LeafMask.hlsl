// One threshold per shoot keeps holes coherent as broadleaf trees shed foliage.
float evergreen=(1-saturate(abs(Family.x-2)))+(1-saturate(abs(Family.x-5)))+(1-saturate(abs(Family.x-6)));
float spring=saturate(1-Year);
float fall=saturate(1-abs(Year-2));
float winter=saturate(Year-2);
float release=saturate(.018 + (1-Life.y)*.24 + spring*.143 + fall*(.175+.22*Life.x) + winter);
float retained=step(release*(1-evergreen*.98),Flex.y);
// Covered wood survives leaf drop. The fine lines are narrower than a mip
// texel at a distance, so the winter test preserves partial coverage.
float bare=winter*(1-evergreen);
float twigs=step(lerp(.78,.218+.564*Flex.y,bare),Twig)*(1-bare*step(.747,Pigment));
float leaf=saturate(Alpha-.27*Alpha*(1-Alpha));
return max(leaf*retained,twigs*max(Alpha,min(.58,2.91*Twig)));
