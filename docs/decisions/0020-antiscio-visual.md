# Antíscia e contra-antíscia na roda

A antíscia reflete a longitude em torno do eixo solsticial: normaliza-se
`180° − longitude` no intervalo de 0° a 360°. A contra-antíscia fica a 180°
da antíscia. São calculadas no frontend a partir das longitudes retornadas pelo
núcleo e exibidas como uma camada visual; não geram aspectos ou conjunções.

As opções de exibição são independentes e ficam desativadas por padrão. São
armazenadas por usuário no banco de dados e sincronizadas entre dispositivos.
A migração adiciona os campos desativados para contas existentes. As posições
refletidas usam glifos translúcidos; a contra-antíscia recebe a marca C.
