"""The colour sets. One colour (sRGB) for each kind of material; what is missing comes from BASE."""
BASE=dict(web='24272A',web2='2B2F33',rubber='1D1F21',boot='202325',sole='17181A',cuff='3B4044',dark='34393D',trim='4A5054',mid='6E6E68',light='9A9688',screw='A39C8A',leather='2A2723',
          primer='77746C',print='C9CFCB',hose='1F2123',pad='232628')
def suit(id,name,main,second,shell,stripe,pack,accent,dark,patch,plate,**k):
    """main: the suit; second: its reinforced panels; dark: collar, pouches, flaps and vest; accent: the pack's hard corners and strap pads."""
    return {**dict(id=id,name=name,main=main,second=second,shell=shell,stripe=stripe,pack=pack,accent=accent,collar=dark,pouch=dark,pack2=dark,vest=dark,patch=patch,plate=plate,shell2='23282B'),**k}
SETS=[
 suit('storm-green',  'Storm green',  '38493F','28372F','2A3034','27557B','1B3655','26466A','24302C','2E423F','7B7A6D',pouch='1A3454',pack2='1D3A5C',vest='2F3E37'),
 suit('harbour-navy', 'Harbour navy', '1C2C47','121C2F','19243A','9FBCCB','4E5A61','8AA7B5','161F30','35556F','6C7980',shell2='171D28',vest='1B273C'),
 suit('breaker-blue', 'Breaker blue', '2B74A6','1F3140','2B709F','D5DEE0','262D33','2A6C99','20282F','1E4A6B','2E6A92'),
 suit('blackwater',   'Blackwater',   '232628','141618','17191B','1AA39E','1D2022','148783','17191B','146B68','2E3235',shell2='1F2224'),
 suit('reef-teal',    'Reef teal',    '1A6562','123534','17302F','D3D9CE','25302F','1C7A75','152827','1C5B58','2A6F6B'),
 suit('urchin-violet','Urchin violet','4F3D78','2E2447','2A2338','A995CC','2A2733','5C4889','231E30','4A3A6E','5A4C7A'),
 suit('kelp-lime',    'Kelp lime',    '879636','30352C','84933A','272C28','2C322E','84933A','272C28','3B4329','7C8748'),
 suit('gull-grey',    'Gull grey',    '6A757D','363E45','66727B','2A5C9A','23406A','2A5C9A','2E363C','28497A','78838A'),
 suit('anemone',      'Anemone',      '7F2C5E','3E1D33','341F2E','D3A3BE','2E2A2F','8A3066','291E27','6B274F','7A3B5F'),
]
