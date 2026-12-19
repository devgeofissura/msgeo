O Kapbom KA-37 é um modem roteador Wi-Fi portátil (MiFi) 4G LTE que usa chip de operadora para compartilhar internet sem fio em viagens, trabalho externo ou áreas sem banda larga fixa.

Principais características

• Conectividade móvel: 4G LTE Cat 4 por chip SIM, com velocidade teórica de até 150 Mbps (varia conforme sinal, operadora e plano).
• Wi-Fi: Suporte a 2,4 GHz e 5 GHz (anúncios costumam indicar conexão para até 10 dispositivos simultâneos).
• Bateria: Recarregável, com autonomia estimada de cerca de 4 a 6 horas, dependendo do uso.
• Na caixa: Geralmente vem com o roteador e cabo USB para recarga.

Quando o Kapbom KA-37 reconhece o chip mas não pega sinal, a causa costuma estar na configuração de APN/rede ou na incompatibilidade de frequência (banda) com a operadora na sua região.
Siga esta ordem para diagnosticar e tentar resolver:

1. Configurar a APN manualmente no painel do modem

Muitos modems portáteis genéricos não puxam a APN brasileira automaticamente:
• Conecte-se ao Wi-Fi do KA-37 pelo celular ou computador.
• Acesse o painel pelo navegador digitando o IP que vem na etiqueta interna (embaixo da bateria ou na tampa — geralmente 192.168.0.1 ou 192.168.1.1) e entre com usuário e senha padrão (admin / admin).
• Cadastre a APN na aba Network / Dial-up / APN:
	• Vivo: Nome Vivo, APN https://vivo.com.br, usuário vivo, senha vivo
	• Claro: Nome Claro, APN https://claro.com.br, usuário claro, senha claro
	• TIM: Nome TIM, APN timbrasil.br, usuário tim, senha tim
• Salve e reinicie o aparelho.

2. Verificar modo de rede e busca manual

• Alterne o modo de rede no painel (em Network Selection): mude de 4G Only para Auto (4G/3G/2G). Se a torre local operar apenas em uma banda 4G que o modem não suporta, ele só conseguirá registrar sinal se estiver liberado para buscar outras faixas.
• Ative o Roaming de dados na interface do modem (algumas operadoras virtuais/MVNOs e regiões exigem roaming ativo para autenticar).
• Faça busca manual de operadora para ver se o rádio do modem enxerga alguma torre próxima. Se a lista voltar totalmente vazia mesmo em área aberta, o problema é hardware ou banda.

3. Checar bloqueio de IMEI ou restrição do chip

• Teste o chip em um celular para confirmar se ele está ativo, com pacote de dados válido e sem PIN bloqueado.
• Atenção ao tipo de plano: alguns chips de planos controle/pós ou IoT têm bloqueio na operadora para uso exclusivo em smartphones ou em IMEI específico, derrubando o registro quando colocados em roteadores MiFi.
• Reset de fábrica: com o aparelho ligado, segure o botão Reset (orifício próximo à bateria/chip) por cerca de 5 a 10 segundos até reiniciar.

4. Limitação de bandas 4G no Brasil (quando não há o que configurar)

Modems portáteis importados de baixo custo muitas vezes operam apenas nas bandas asiáticas/europeias (como B1, B3, B5, B8, B38, B40) e não possuem a Banda 28 (700 MHz) — principal frequência de alcance 4G usada por Vivo, Claro e TIM no interior e dentro de imóveis no Brasil.
• Teste em local aberto (na rua ou próximo a uma janela alta): se pegar sinal fora de casa e zerar dentro, é limitação de antena interna ou falta da Banda 28.
• Teste com chip de outra operadora: na mesma cidade, uma operadora pode transmitir na Banda 3 (1800 MHz) ou Banda 7 (2600 MHz) — que esses modems costumam suportar — enquanto outra usa apenas 700 MHz.


Preencha os campos da APN da Claro (identificada pelo código MCC 724 e MNC 05 que o roteador já leu do seu chip) e mude o PDP Type para IPv4, pois o valor -1 indica que nenhum perfil está ativo.

Como preencher cada campo na tela

Na aba Mobile Network / APN Setting, altere os valores para ficar exatamente assim:
• APN Name: Claro
• MCC: 724 (mantenha como está)
• MNC: 05 (mantenha como está)
• APN: claro.com.br (digite sem https://)
• PDP Type: IPv4 (se houver opção IPv4/IPv6, prefira IPv4 primeiro para garantir compatibilidade com firmwares mais antigos)
• Username: claro
• PassWord: claro
• Auth Type: PAP ou None (teste com PAP primeiro; se não conectar, mude para None)
• Proxy: deixe em branco ou none
• Port: deixe em branco ou apague o 8080 (alguns modems exigem deixar vazio quando não há proxy)

Passos seguintes após salvar

1. Ative o perfil criado: Salve as alterações e verifique se o campo APN In Using mudou de none para Claro.
2. Reinicie o modem: Desligue e ligue o KA-37 pelo botão físico (ou pela opção Reboot no painel) para que ele tente registrar na rede com os novos dados.
3. Atenção ao sinal de antena vs. dados: A APN libera a conexão de dados (internet). Se mesmo após configurar a APN e reiniciar em um local aberto as barras de sinal continuarem zeradas (No Service), o problema é falta de cobertura nas bandas que o hardware suporta (como a ausência da Banda 28 de 700 MHz da Claro na sua rua).
Depois de salvar e reiniciar o roteador, me conte:
• Se o campo APN In Using passou a mostrar Claro
• Se apareceu alguma barra de sinal ou mensagem de status na tela inicial do painel